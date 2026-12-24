//
// miniJVM Immix heap: malloc compatibility and block backends.
//
// Phase B layout: the heap grows in aligned chunks that are tiled into
// block_size blocks; each block is split into line_size lines. Mutators bump
// allocate inside holes; object start positions are tracked in a side bitmap
// and live data is tracked with per-line mark bytes. Only selective STW
// evacuation may change the addresses of unpinned objects.
//
// Deviations from the original plan in minijvm-memory-footprint-analysis.md
// are listed in that document, section 16.
//

#if defined(__APPLE__) && !defined(_DARWIN_C_SOURCE)
/* jvm.h -> tinycthread.h defines _POSIX_C_SOURCE, which makes Darwin's
 * <sys/mman.h> hide MAP_ANONYMOUS, MADV_DONTNEED and madvise(). */
#define _DARWIN_C_SOURCE
#endif

#include "immix.h"
#include "garbage.h"

#include <limits.h>
#include <string.h>
#if defined(_MSC_VER)
#include <intrin.h>
#endif

#if defined(_WIN32) || defined(_WIN64)
#include <windows.h>
#else
#include <sys/mman.h>
#include <unistd.h>
#endif

#define IMMIX_HEAP_MAGIC 0x494d4d58u /* IMMX */

#define IMMIX_LINE_BITS 32u

/* Publish per-mutator debt at least every 256 KiB; publishing costs the
 * global heap lock, so it must stay far below the debt trigger floor. */
#define IMMIX_DEBT_PUBLISH_BYTES (256u * 1024u)
#define IMMIX_LOS_BUCKET_COUNT 256u

/* Exact mode uses byte offsets in a 32 KiB block. The 64-byte line_state
 * allocation is either a line bitmap OR this index, never both. A zero mask
 * is a valid exhausted index, so the mode is tracked separately. */
#define IMMIX_GAP_BINS 22u /* 16..120 by 8, then 128..32767 by powers of two */
#define IMMIX_GAP_END UINT16_MAX
#define IMMIX_GAP_MIN ((sizeof(Instance) + 7u) & ~(size_t)7u)

typedef struct ImmixGapIndex {
    u32 mask;
    u16 heads[IMMIX_GAP_BINS];
} ImmixGapIndex;

typedef struct ImmixGap {
    u16 size;
    u16 next;
    u16 first_line; /* original first whole line offset, retained on split */
} ImmixGap;

typedef struct ImmixBlockList {
    ImmixBlock *head;
    ImmixBlock *tail;
    u32 count;
} ImmixBlockList;

typedef struct ImmixLargeObject {
    struct ImmixLargeObject *next;
    struct ImmixLargeObject *hash_next;
    void *address;     /* aligned object address */
    void *reservation; /* raw reservation base, required for release */
    size_t size;
    size_t reserved_size;
    u8 marked_epoch;
    u8 kind;
} ImmixLargeObject;

/*
 * Side metadata lives outside the Java object area (plain jvm_calloc), so a
 * decommitted block keeps its maps and can be recommitted cheaply.
 */
struct ImmixBlock {
    ImmixBlock *next;
    ImmixChunk *chunk;
    u8 *start;
    u32 *line_marks;   /* one bit per line covered by a live object */
    u32 *line_state;   /* allocated or reserved lines, including active tails */
    u8 *object_starts; /* bitmap over block offsets at object_alignment */
    u8 *pub_cursor;    /* published bump cursor while the owner is parked */
    u8 *pub_limit;
    u32 index_in_chunk;
    u32 live_bytes;
    u32 live_object_count;
    u32 free_line_count;
    u16 best_hole_line;  /* largest free run, cached for O(1) acquisition filter */
    u16 best_hole_lines;
    ImmixBlockState state;
    u8 ever_used;      /* 0 -> object pages are still OS zero, may skip memset */
    u8 decommitted;    /* 1 -> pages returned to the OS, needs recommit */
    u8 pending_obj_sweep; /* 1 -> dead starts not yet cleared (lazy sweep) */
    u8 pinned; /* reset at collection begin */
    u8 exact; /* line_state holds an ImmixGapIndex */
    u16 max_gap; /* cached only while linked in the heap's exact lists */
};

struct ImmixChunk {
    ImmixChunk *next;
    void *reservation; /* raw reservation base returned by the platform */
    u8 *block_base;    /* block-aligned start of the usable region */
    size_t reserved_size;
    size_t committed_size;
    u32 block_count;
    ImmixBlock *blocks;
    u8 *metadata;
    size_t metadata_size;
    u8 emergency;
};

struct ImmixHeap {
    u32 magic;
    MiniJVM *jvm;
    ImmixConfig config;
    ImmixPlatformOps platform;
    ImmixVmOps vm_ops;
    spinlock_t lock;

    ImmixChunk *chunks;
    ImmixChunk *chunk_lookup_hint;
    ImmixChunk **chunk_index; /* sorted by block_base for fast address lookup */
    u32 chunk_index_count;
    u32 chunk_index_capacity;
    ImmixLargeObject *large_objects;
    ImmixLargeObject *large_object_buckets[IMMIX_LOS_BUCKET_COUNT];
    ImmixBlockList free_blocks;
    ImmixBlockList recyclable_blocks;
    ImmixBlockList gap_blocks[IMMIX_GAP_BINS]; /* keyed by largest remaining gap */
    u32 gap_mask;
    ImmixBlockList active_blocks; /* bookkeeping count only; owned blocks are unlinked */
    ImmixBlockList full_blocks;
    ImmixBlockList collecting_blocks;
    ImmixBlockList pending_sweep_blocks; /* lazy sweep: dead starts not cleared */

    ImmixMutator *mutators; /* registry of attached mutators */
    u32 lines_per_block;
    u32 line_bitmap_bytes;
    u32 start_bitmap_bytes;
    u8 block_size_shift;
    u8 line_size_shift;
    u8 object_alignment_shift;
    u64 java_tracked; /* Java bytes included in pri_alloc, under heap->lock */
    u64 managed_capacity_bytes; /* usable block bytes + live LOS storage */

    ImmixStats stats;
    ImmixCollectionReason collection_reason;
    ImmixMemoryPressure memory_pressure;
    u8 collecting;
    u8 mark_epoch;
};

struct ImmixMutator {
    ImmixHeap *heap;
    JavaThreadInfo *thread_info;
    struct ImmixMutator *next;
    ImmixBlock *block;
    u8 *cursor;
    u8 *limit;
    u8 *hole_start;
    u64 allocated_bytes;
    u64 local_debt;
    u64 local_count;
    u32 gap_first_line;
    u32 gap_used;
    u32 gap_subline;
};

/* Phase-B backend boundary. */
static ImmixResult immix_block_backend_initialize(ImmixHeap *heap);
static void immix_block_backend_shutdown(ImmixHeap *heap);
static ImmixResult immix_chunk_create(ImmixHeap *heap, size_t chunk_bytes,
                                      s32 emergency);
static ImmixResult immix_block_mutator_initialize(ImmixMutator *mutator);
static void immix_block_mutator_flush(ImmixMutator *mutator);
static void immix_block_mutator_release(ImmixMutator *mutator);
typedef enum {
    IMMIX_FAST, IMMIX_SLOW_ASYNC, IMMIX_SLOW_SAFEPOINT
} ImmixAllocMode;

static void *immix_block_allocate(ImmixMutator *mutator,
                                  size_t size,
                                  ImmixObjectKind kind,
                                  ImmixAllocMode mode);
static ImmixResult immix_block_mark_object(ImmixHeap *heap,
                                           MemoryBlock *object,
                                           size_t object_size, ImmixChunk **hint);
static ImmixResult immix_block_object_size(const ImmixHeap *heap,
                                           const ImmixBlock *block,
                                           const u8 *address,
                                           size_t raw_size,
                                           size_t *out_aligned_size);
static inline size_t immix_block_aligned_size_at_start_bit(
        const ImmixHeap *heap, u32 bit, s32 raw_size);
static ImmixResult immix_block_mark_range(ImmixHeap *heap,
                                          ImmixBlock *block,
                                          const u8 *address,
                                          size_t aligned_size, int parallel);
static ImmixResult immix_block_sweep(ImmixHeap *heap, const ImmixSweepOps *ops);
static ImmixResult immix_block_visit_objects(ImmixHeap *heap,
                                             ImmixObjectVisitor visitor,
                                             void *context);
static s32 immix_block_contains(const ImmixHeap *heap, const void *address);
static s32 immix_block_is_large_object(const ImmixHeap *heap, const void *object);
static ImmixResult immix_block_trim(ImmixHeap *heap, size_t target_committed_bytes);

/* ------------------------------------------------------------------------- */
/* Platform defaults                                                         */
/* ------------------------------------------------------------------------- */

static void *immix_platform_reserve_default(void *context, size_t size, size_t alignment) {
#if defined(_WIN32) || defined(_WIN64)
    (void) context;
    (void) alignment;
    if (size == 0) return NULL;
    return VirtualAlloc(NULL, size, MEM_RESERVE, PAGE_NOACCESS);
#else
    void *result;
    int flags = MAP_PRIVATE | MAP_ANONYMOUS;
    (void) context;
    (void) alignment;
    if (size == 0) return NULL;
#ifdef MAP_NORESERVE
    flags |= MAP_NORESERVE;
#endif
    result = mmap(NULL, size, PROT_NONE, flags, -1, 0);
    return result == MAP_FAILED ? NULL : result;
#endif
}

static ImmixResult immix_platform_commit_default(void *context, void *address, size_t size) {
    if (!address || size == 0) return IMMIX_ERR_INVALID_ARGUMENT;
#if defined(_WIN32) || defined(_WIN64)
    (void) context;
    if (!VirtualAlloc(address, size, MEM_COMMIT, PAGE_READWRITE)) {
        return IMMIX_ERR_OUT_OF_MEMORY;
    }
    return IMMIX_OK;
#else
    (void) context;
#if defined(__APPLE__)
    /* Pairs with MADV_FREE_REUSABLE in decommit; makes the pages valid for
     * reuse again.  Harmless on never-reusable ranges. */
    (void) madvise(address, size, MADV_FREE_REUSE);
#endif
    if (mprotect(address, size, PROT_READ | PROT_WRITE) != 0) {
        return IMMIX_ERR_OUT_OF_MEMORY;
    }
    return IMMIX_OK;
#endif
}

static ImmixResult immix_platform_decommit_default(void *context, void *address, size_t size) {
    if (!address || size == 0) return IMMIX_ERR_INVALID_ARGUMENT;
#if defined(_WIN32) || defined(_WIN64)
    (void) context;
    if (!VirtualFree(address, size, MEM_DECOMMIT)) {
        return IMMIX_ERR_OUT_OF_MEMORY;
    }
    return IMMIX_OK;
#else
    (void) context;
#if defined(__APPLE__)
    /* Darwin treats MADV_DONTNEED as a hint: it returns success but keeps
     * the pages resident with their old contents, so a trimmed block would
     * come back with stale bytes and no memory would be returned at all.
     * MADV_FREE_REUSABLE actually queues the pages for reclaim; contents
     * after reuse are unspecified, so the allocator must not rely on
     * recommitted blocks being pre-zeroed (see immix_block_try_acquire). */
    if (madvise(address, size, MADV_FREE_REUSABLE) == 0) {
        return IMMIX_OK;
    }
#endif
    if (madvise(address, size, MADV_DONTNEED) != 0) {
        return IMMIX_ERR_OUT_OF_MEMORY;
    }
    return IMMIX_OK;
#endif
}

static void immix_platform_release_default(void *context, void *address, size_t size) {
    if (!address) return;
#if defined(_WIN32) || defined(_WIN64)
    (void) size;
    (void) context;
    VirtualFree(address, 0, MEM_RELEASE);
#else
    (void) context;
    munmap(address, size);
#endif
}

static ImmixPlatformOps immix_default_platform_ops(void) {
    ImmixPlatformOps ops;
    memset(&ops, 0, sizeof(ops));
    ops.reserve = immix_platform_reserve_default;
    ops.commit = immix_platform_commit_default;
    ops.decommit = immix_platform_decommit_default;
    ops.release = immix_platform_release_default;
    return ops;
}

/* ------------------------------------------------------------------------- */
/* Small helpers                                                             */
/* ------------------------------------------------------------------------- */

static s32 immix_is_power_of_two(size_t value) {
    return value != 0 && (value & (value - 1)) == 0;
}

static inline size_t immix_align_up(size_t value, size_t alignment) {
    size_t mask;

    /* Alignment is validated when the heap is created. */
    mask = alignment - 1;
    if (value > SIZE_MAX - mask) return 0;
    return (value + mask) & ~mask;
}

static u8 immix_log2_power_of_two(size_t value) {
    u8 shift = 0;
    while (value > 1) {
        value >>= 1;
        shift++;
    }
    return shift;
}

static ImmixResult immix_chunk_index_reserve(ImmixHeap *heap, u32 required) {
    ImmixChunk **index;
    u32 capacity;
    size_t old_bytes, new_bytes;

    if (required <= heap->chunk_index_capacity) return IMMIX_OK;
    capacity = heap->chunk_index_capacity ? heap->chunk_index_capacity : 8u;
    while (capacity < required) {
        if (capacity > UINT32_MAX / 2u) {
            capacity = required;
            break;
        }
        capacity *= 2u;
    }
    new_bytes = (size_t) capacity * sizeof(*heap->chunk_index);
    if (new_bytes > UINT_MAX) return IMMIX_ERR_OUT_OF_MEMORY;
    index = (ImmixChunk **) jvm_realloc(heap->chunk_index, (u32) new_bytes);
    if (!index) return IMMIX_ERR_OUT_OF_MEMORY;

    old_bytes = (size_t) heap->chunk_index_capacity * sizeof(*heap->chunk_index);
    heap->chunk_index = index;
    heap->chunk_index_capacity = capacity;
    heap->stats.metadata_bytes += (u64) (new_bytes - old_bytes);
    return IMMIX_OK;
}

static void immix_chunk_index_insert(ImmixHeap *heap, ImmixChunk *chunk) {
    u32 low = 0, high = heap->chunk_index_count;
    uintptr_t base = (uintptr_t) chunk->block_base;

    while (low < high) {
        u32 mid = low + ((high - low) >> 1);
        if ((uintptr_t) heap->chunk_index[mid]->block_base < base) low = mid + 1;
        else high = mid;
    }
    memmove(heap->chunk_index + low + 1, heap->chunk_index + low,
            (size_t) (heap->chunk_index_count - low) * sizeof(*heap->chunk_index));
    heap->chunk_index[low] = chunk;
    heap->chunk_index_count++;
}

static void immix_chunk_index_remove(ImmixHeap *heap, ImmixChunk *chunk) {
    u32 i;
    for (i = 0; i < heap->chunk_index_count; i++) {
        if (heap->chunk_index[i] == chunk) {
            memmove(heap->chunk_index + i, heap->chunk_index + i + 1,
                    (size_t) (heap->chunk_index_count - i - 1) * sizeof(*heap->chunk_index));
            heap->chunk_index_count--;
            return;
        }
    }
}

static s32 immix_heap_is_valid(const ImmixHeap *heap) {
    return heap != NULL && heap->magic == IMMIX_HEAP_MAGIC;
}

static u32 immix_line_of(const ImmixHeap *heap, const u8 *block_start, const u8 *address) {
    return (u32) ((size_t) (address - block_start) >> heap->line_size_shift);
}

static const u8 *immix_line_address(const ImmixHeap *heap, const ImmixBlock *block, u32 line) {
    return block->start + (size_t) line * heap->config.line_size;
}

static u32 immix_start_index_of(const ImmixHeap *heap, const ImmixBlock *block,
                                const u8 *address) {
    return (u32) ((size_t) (address - block->start) >> heap->object_alignment_shift);
}

static u32 immix_ctz8(u8 value) {
#if defined(_MSC_VER)
    unsigned long index;
    _BitScanForward(&index, (unsigned long) value);
    return (u32) index;
#elif defined(__GNUC__) || defined(__clang__)
    return (u32) __builtin_ctz((unsigned int) value);
#else
    u32 count = 0;
    while ((value & 1u) == 0u) {
        value >>= 1;
        count++;
    }
    return count;
#endif
}

static inline u32 immix_ctz64(u64 value) {
#if defined(_MSC_VER)
    unsigned long index;
    u32 low = (u32) value;
    if (low) {
        _BitScanForward(&index, (unsigned long) low);
        return (u32) index;
    }
    _BitScanForward(&index, (unsigned long) (value >> 32));
    return 32u + (u32) index;
#elif defined(__GNUC__) || defined(__clang__)
    return (u32) __builtin_ctzll((unsigned long long) value);
#else
    u32 count = 0;
    while ((value & 1u) == 0u) {
        value >>= 1;
        count++;
    }
    return count;
#endif
}

/* Finds the next set object-start bit without testing every alignment slot. */
static s32 immix_next_start_bit(const ImmixHeap *heap,
                                const ImmixBlock *block,
                                u32 from_bit,
                                u32 *out_bit) {
    u32 byte_index = from_bit >> 3;
    u32 bit_in_byte = from_bit & 7u;

#if defined(_WIN32) || defined(_WIN64) || \
    (defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__)
    /* The bitmap stores the first byte in the low bits of a little-endian
     * word. Skip eight empty bytes at a time, while memcpy keeps the loads
     * valid for every alignment and strict-aliasing mode. */
    if (bit_in_byte != 0 && byte_index < heap->start_bitmap_bytes) {
        u8 value = block->object_starts[byte_index] &
                   (u8) (0xffu << bit_in_byte);
        if (value != 0) {
            *out_bit = (byte_index << 3) + immix_ctz8(value);
            return 1;
        }
        byte_index++;
        bit_in_byte = 0;
    }
    while (byte_index < heap->start_bitmap_bytes && (byte_index & 7u) != 0) {
        u8 value = block->object_starts[byte_index];
        if (value != 0) {
            *out_bit = (byte_index << 3) + immix_ctz8(value);
            return 1;
        }
        byte_index++;
    }
    while (byte_index + sizeof(u64) <= heap->start_bitmap_bytes) {
        u64 value;
        memcpy(&value, block->object_starts + byte_index, sizeof(value));
        if (value != 0) {
            *out_bit = (byte_index << 3) + immix_ctz64(value);
            return 1;
        }
        byte_index += (u32) sizeof(u64);
    }
#endif
    while (byte_index < heap->start_bitmap_bytes) {
        u8 value = block->object_starts[byte_index];
        if (bit_in_byte != 0) {
            value &= (u8) (0xffu << bit_in_byte);
        }
        if (value != 0) {
            *out_bit = (byte_index << 3) + immix_ctz8(value);
            return 1;
        }
        byte_index++;
        bit_in_byte = 0;
    }
    return 0;
}

typedef struct _ImmixStartBitIterator {
    u32 next_byte;
    u32 word_byte;
    u32 fallback_bit;
    u64 pending;
} ImmixStartBitIterator;

/* Reads each bitmap word once, then consumes all of its set bits before
 * loading the next word. This avoids reloading the same word for every object. */
static inline s32 immix_start_bit_iterator_next(const ImmixHeap *heap,
                                                const ImmixBlock *block,
                                                ImmixStartBitIterator *iterator,
                                                u32 *out_bit) {
#if defined(_WIN32) || defined(_WIN64) || \
    (defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__)
    while (iterator->pending == 0 && iterator->next_byte < heap->start_bitmap_bytes) {
        u32 available = heap->start_bitmap_bytes - iterator->next_byte;
        iterator->word_byte = iterator->next_byte;
        iterator->pending = 0;
        if (available >= sizeof(iterator->pending)) {
            memcpy(&iterator->pending, block->object_starts + iterator->next_byte,
                   sizeof(iterator->pending));
            iterator->next_byte += (u32) sizeof(iterator->pending);
        } else {
            memcpy(&iterator->pending, block->object_starts + iterator->next_byte,
                   available);
            iterator->next_byte = heap->start_bitmap_bytes;
        }
    }
    if (iterator->pending == 0) return 0;
    *out_bit = (iterator->word_byte << 3) + immix_ctz64(iterator->pending);
    iterator->pending &= iterator->pending - 1u;
    return 1;
#else
    if (!immix_next_start_bit(heap, block, iterator->fallback_bit, out_bit)) return 0;
    iterator->fallback_bit = *out_bit + 1u;
    return 1;
#endif
}

static void immix_start_bit_set(const ImmixHeap *heap, ImmixBlock *block, const u8 *address) {
    u32 index = immix_start_index_of(heap, block, address);
    block->object_starts[index >> 3] |= (u8) (1u << (index & 7));
}

static void immix_start_bit_clear(const ImmixHeap *heap, ImmixBlock *block, const u8 *address) {
    u32 index = immix_start_index_of(heap, block, address);
    block->object_starts[index >> 3] &= (u8) ~(1u << (index & 7));
}

static s32 immix_start_bit_test(const ImmixHeap *heap, const ImmixBlock *block,
                                const u8 *address) {
    u32 index = immix_start_index_of(heap, block, address);
    return (block->object_starts[index >> 3] >> (index & 7)) & 1;
}

static ImmixBlock *immix_lookup_block(ImmixHeap *heap, const void *address, ImmixChunk **hint) {
    ImmixChunk *chunk;
    uintptr_t addr = (uintptr_t) address;
    u32 low, high;

    if (!address) return NULL;
    chunk = *hint;
    if (chunk) {
        uintptr_t base = (uintptr_t) chunk->block_base;
        uintptr_t end = base + (size_t) chunk->block_count * heap->config.block_size;
        if (addr >= base && addr < end) {
            return &chunk->blocks[(addr - base) >> heap->block_size_shift];
        }
    }
    low = 0;
    high = heap->chunk_index_count;
    while (low < high) {
        u32 mid = low + ((high - low) >> 1);
        chunk = heap->chunk_index[mid];
        uintptr_t base = (uintptr_t) chunk->block_base;
        uintptr_t end = base + (size_t) chunk->block_count * heap->config.block_size;
        if (addr < base) {
            high = mid;
        } else if (addr >= end) {
            low = mid + 1;
        } else {
            *hint = chunk;
            return &chunk->blocks[(addr - base) >> heap->block_size_shift];
        }
    }
    return NULL;
}

static ImmixBlock *immix_block_of_address(ImmixHeap *heap, const void *address) {
    return immix_lookup_block(heap, address, &heap->chunk_lookup_hint);
}

static u32 immix_los_bucket_of(const void *address) {
    uintptr_t value = (uintptr_t) address;
    value ^= value >> 17;
    value ^= value >> 9;
    return (u32) value & (IMMIX_LOS_BUCKET_COUNT - 1u);
}

static ImmixLargeObject *immix_los_record_of(ImmixHeap *heap, const void *address) {
    ImmixLargeObject *los;
    u32 bucket;

    if (!address) return NULL;
    bucket = immix_los_bucket_of(address);
    for (los = heap->large_object_buckets[bucket]; los; los = los->hash_next) {
        if (los->address == address) return los;
    }
    return NULL;
}

static void immix_los_hash_insert(ImmixHeap *heap, ImmixLargeObject *los) {
    u32 bucket = immix_los_bucket_of(los->address);
    los->hash_next = heap->large_object_buckets[bucket];
    heap->large_object_buckets[bucket] = los;
}

static void immix_los_hash_remove(ImmixHeap *heap, ImmixLargeObject *los) {
    u32 bucket = immix_los_bucket_of(los->address);
    ImmixLargeObject **link = &heap->large_object_buckets[bucket];
    while (*link) {
        if (*link == los) {
            *link = los->hash_next;
            los->hash_next = NULL;
            return;
        }
        link = &(*link)->hash_next;
    }
}

/* ------------------------------------------------------------------------- */
/* Block lists (all mutations happen under heap->lock)                       */
/* ------------------------------------------------------------------------- */

static void immix_block_list_push(ImmixBlockList *list, ImmixBlock *block) {
    block->next = NULL;
    if (list->tail) {
        list->tail->next = block;
    } else {
        list->head = block;
    }
    list->tail = block;
    list->count++;
}

static ImmixBlock *immix_block_list_pop(ImmixBlockList *list) {
    ImmixBlock *block = list->head;
    if (!block) return NULL;
    list->head = block->next;
    if (!list->head) list->tail = NULL;
    block->next = NULL;
    list->count--;
    return block;
}

static void immix_block_list_unlink(ImmixBlockList *list, ImmixBlock *block) {
    ImmixBlock *cursor = list->head;
    ImmixBlock *prev = NULL;

    while (cursor) {
        if (cursor == block) {
            if (prev) prev->next = cursor->next;
            else list->head = cursor->next;
            if (list->tail == block) {
                list->tail = prev;
                if (!list->tail) list->head = NULL;
            }
            block->next = NULL;
            list->count--;
            return;
        }
        prev = cursor;
        cursor = cursor->next;
    }
}

/* ------------------------------------------------------------------------- */
/* Statistics helpers                                                        */
/* ------------------------------------------------------------------------- */

/* Use one snapshot for both counters so fresh allocations never increase
 * their own target. Lazy sweep can still refine the survivor estimate. */
static u64 immix_debt_target(const ImmixConfig *config, const ImmixStats *stats) {
    u64 target = config->allocation_debt_limit;
    u64 percent = config->debt_growth_percent;
    if (percent) {
        u64 base = stats->live_bytes;
        u64 remainder, growth;
        if (config->backend == IMMIX_BACKEND_BLOCK) {
            base = base > stats->allocation_debt ? base - stats->allocation_debt : 0;
        }
        remainder = (base % 100u) * percent / 100u;
        growth = base / 100u > (UINT64_MAX - remainder) / percent
                 ? UINT64_MAX : (base / 100u) * percent + remainder;
        if (growth > target) target = growth;
    }
    if (config->backend == IMMIX_BACKEND_BLOCK && target > IMMIX_MAX_ALLOCATION_DEBT)
        target = IMMIX_MAX_ALLOCATION_DEBT;
    return target;
}

/* Called under heap->lock for a batch or a large object. Only wake on
 * crossings. A single large allocation may cross both thresholds at once. */
static s32 immix_add_debt_locked(ImmixHeap *heap, u64 bytes) {
    u64 before = heap->stats.allocation_debt;
    u64 after = before + bytes;
    heap->stats.allocation_debt = after;
    if (after >= IMMIX_URGENT_ALLOCATION_DEBT)
        return before < IMMIX_URGENT_ALLOCATION_DEBT;
    if (after < heap->config.allocation_debt_limit || before >= IMMIX_MAX_ALLOCATION_DEBT)
        return 0;
    u64 target = immix_debt_target(&heap->config, &heap->stats);
    return before < target && after >= target;
}

static void immix_wake_collector(ImmixHeap *heap) {
    GcCollector *collector = heap->jvm->collector;
    /* A hint, not an explicit request: recheck the debt after waking, even
     * if a collection reset it between the unlock and this notification. */
    if (collector && collector->immix_heap == heap)
        gc_wakeup_notify(&collector->wakeup);
}

static void immix_publish_mutator_stats(ImmixHeap *heap, ImmixMutator *mutator) {
    if (mutator->local_debt == 0 && mutator->local_count == 0) return;
    spin_lock(&heap->lock);
    heap->stats.requested_bytes += mutator->local_debt;
    heap->stats.live_bytes += mutator->local_debt;
    s32 wake = immix_add_debt_locked(heap, mutator->local_debt);
    heap->stats.allocation_count += mutator->local_count;
    heap->stats.live_object_count += mutator->local_count;
    mutator->allocated_bytes += mutator->local_debt;
    mutator->local_debt = 0;
    mutator->local_count = 0;
    spin_unlock(&heap->lock);
    if (wake) immix_wake_collector(heap);
}

static void immix_record_fast_allocation(ImmixMutator *mutator, size_t aligned_size) {
    mutator->local_debt += (u64) aligned_size;
    mutator->local_count++;
    if (mutator->local_debt >= IMMIX_DEBT_PUBLISH_BYTES) {
        immix_publish_mutator_stats(mutator->heap, mutator);
    }
}

static void immix_stats_record_allocation_failure(ImmixHeap *heap) {
    spin_lock(&heap->lock);
    heap->stats.failed_allocation_count++;
    spin_unlock(&heap->lock);
}

static void immix_stats_record_release(ImmixHeap *heap, size_t size) {
    u64 released = (u64) size;
    u64 requested_released = released;

    spin_lock(&heap->lock);
    if (released > heap->stats.live_bytes) released = heap->stats.live_bytes;
    if (requested_released > heap->stats.requested_bytes) {
        requested_released = heap->stats.requested_bytes;
    }
    heap->stats.live_bytes -= released;
    heap->stats.requested_bytes -= requested_released;
    heap->stats.reclaimed_bytes += released;
    if (heap->stats.live_object_count > 0) heap->stats.live_object_count--;
    spin_unlock(&heap->lock);
}

/* ------------------------------------------------------------------------- */
/* Malloc backend (Phase A)                                                  */
/* ------------------------------------------------------------------------- */

static void *immix_malloc_allocate(ImmixMutator *mutator,
                                   size_t size,
                                   ImmixObjectKind kind) {
    ImmixHeap *heap = mutator->heap;
    void *result;
    size_t aligned_size;
    s32 is_large;

    aligned_size = immix_align_up(size, heap->config.object_alignment);
    if (aligned_size == 0 || aligned_size > UINT_MAX) {
        immix_stats_record_allocation_failure(heap);
        return NULL;
    }

    result = heap->config.zero_on_allocate
             ? jvm_calloc((u32) aligned_size)
             : jvm_malloc((u32) aligned_size);
    if (!result) {
        immix_stats_record_allocation_failure(heap);
        return NULL;
    }

    is_large = kind == IMMIX_OBJECT_LARGE ||
               aligned_size >= heap->config.large_object_threshold;
    spin_lock(&heap->lock);
    heap->stats.requested_bytes += (u64) aligned_size;
    heap->stats.live_bytes += (u64) aligned_size;
    heap->stats.allocation_debt += (u64) aligned_size;
    heap->stats.allocation_count++;
    heap->stats.live_object_count++;
    if (is_large) {
        heap->stats.large_object_bytes += (u64) aligned_size;
        heap->stats.large_object_count++;
    }
    spin_unlock(&heap->lock);
    mutator->allocated_bytes += (u64) aligned_size;
    return result;
}

/* ------------------------------------------------------------------------- */
/* Public configuration / lifecycle                                          */
/* ------------------------------------------------------------------------- */

void immix_config_init(ImmixConfig *config) {
    if (!config) return;

    memset(config, 0, sizeof(ImmixConfig));
    config->api_version = IMMIX_API_VERSION;
    config->backend = IMMIX_BACKEND_MALLOC;
    config->initial_chunk_size = IMMIX_DEFAULT_CHUNK_SIZE;
    config->growth_chunk_size = IMMIX_DEFAULT_CHUNK_SIZE;
    config->allocation_debt_limit = IMMIX_DEFAULT_MIN_ALLOCATION_DEBT;
    config->emergency_reserve_size = IMMIX_DEFAULT_EMERGENCY_RESERVE;
    config->block_size = IMMIX_DEFAULT_BLOCK_SIZE;
    config->line_size = IMMIX_DEFAULT_LINE_SIZE;
    config->object_alignment = IMMIX_DEFAULT_OBJECT_ALIGNMENT;
    config->large_object_threshold = IMMIX_DEFAULT_LARGE_OBJECT_THRESHOLD;
    config->gc_trigger_percent = IMMIX_DEFAULT_GC_TRIGGER_PERCENT;
    config->debt_growth_percent = IMMIX_DEFAULT_DEBT_GROWTH_PERCENT;
    config->zero_on_allocate = 1;
    config->enable_decommit = 1;
}

static ImmixResult immix_validate_config(const ImmixConfig *config) {
    if (!config || config->api_version != IMMIX_API_VERSION) {
        return IMMIX_ERR_INVALID_ARGUMENT;
    }
    if (config->backend != IMMIX_BACKEND_MALLOC &&
        config->backend != IMMIX_BACKEND_BLOCK) {
        return IMMIX_ERR_INVALID_ARGUMENT;
    }
    if (!immix_is_power_of_two(config->block_size) ||
        !immix_is_power_of_two(config->line_size) ||
        !immix_is_power_of_two(config->object_alignment)) {
        return IMMIX_ERR_INVALID_ARGUMENT;
    }
    if (config->exact_holes && (config->block_size != 32768 || config->line_size != 64 ||
                                config->object_alignment != 8 || sizeof(ImmixGapIndex) > 64)) {
        return IMMIX_ERR_INVALID_ARGUMENT;
    }
    if (config->line_size >= config->block_size ||
        config->block_size % config->line_size != 0 ||
        config->object_alignment > config->line_size) {
        return IMMIX_ERR_INVALID_ARGUMENT;
    }
    if (config->large_object_threshold == 0 ||
        config->large_object_threshold >= config->block_size) {
        return IMMIX_ERR_INVALID_ARGUMENT;
    }
    if (config->gc_trigger_percent == 0 ||
        config->gc_trigger_percent >= 100) {
        return IMMIX_ERR_INVALID_ARGUMENT;
    }
    if (config->heap_limit != 0 &&
        config->heap_limit < config->block_size) {
        return IMMIX_ERR_INVALID_ARGUMENT;
    }
    if (config->initial_chunk_size < config->block_size ||
        config->initial_chunk_size % config->block_size != 0 ||
        config->growth_chunk_size < config->block_size ||
        config->growth_chunk_size % config->block_size != 0) {
        return IMMIX_ERR_INVALID_ARGUMENT;
    }
    return IMMIX_OK;
}

ImmixResult immix_heap_create(MiniJVM *jvm,
                              const ImmixConfig *config,
                              const ImmixPlatformOps *platform,
                              const ImmixVmOps *vm_ops,
                              ImmixHeap **out_heap) {
    ImmixConfig local_config;
    ImmixHeap *heap;
    ImmixResult result;

    if (!jvm || !out_heap) return IMMIX_ERR_INVALID_ARGUMENT;
    *out_heap = NULL;

    if (config) {
        local_config = *config;
    } else {
        immix_config_init(&local_config);
    }

    result = immix_validate_config(&local_config);
    if (result != IMMIX_OK) return result;

    /* Keep the default 1 MiB reserve on ordinary mobile/desktop heaps, but
     * do not let it dominate deliberately tiny test/embedded heaps. */
    if (local_config.backend == IMMIX_BACKEND_BLOCK) {
        if (local_config.heap_limit == 0 ||
            local_config.emergency_reserve_size == 0) {
            local_config.emergency_reserve_size = 0;
        } else {
            size_t reserve_cap = local_config.heap_limit / 16u;
            reserve_cap -= reserve_cap % local_config.block_size;
            local_config.emergency_reserve_size -=
                    local_config.emergency_reserve_size % local_config.block_size;
            if (local_config.emergency_reserve_size > reserve_cap) {
                local_config.emergency_reserve_size = reserve_cap;
            }
        }
    } else {
        local_config.emergency_reserve_size = 0;
    }

    heap = (ImmixHeap *) jvm_calloc((u32) sizeof(ImmixHeap));
    if (!heap) return IMMIX_ERR_OUT_OF_MEMORY;

    heap->magic = IMMIX_HEAP_MAGIC;
    heap->jvm = jvm;
    heap->config = local_config;
    heap->platform = platform ? *platform : immix_default_platform_ops();
    if (vm_ops) heap->vm_ops = *vm_ops;
    spin_init(&heap->lock, 0);
    heap->block_size_shift = immix_log2_power_of_two(local_config.block_size);
    heap->line_size_shift = immix_log2_power_of_two(local_config.line_size);
    heap->object_alignment_shift = immix_log2_power_of_two(local_config.object_alignment);
    heap->lines_per_block = local_config.block_size / local_config.line_size;
    heap->line_bitmap_bytes = ((heap->lines_per_block + 31u) / IMMIX_LINE_BITS) * sizeof(u32);
    heap->start_bitmap_bytes =
            (local_config.block_size / local_config.object_alignment + 7) / 8;

    if (heap->config.backend == IMMIX_BACKEND_BLOCK) {
        if (!heap->platform.reserve || !heap->platform.commit ||
            !heap->platform.decommit || !heap->platform.release) {
            result = IMMIX_ERR_INVALID_ARGUMENT;
        } else {
            result = immix_block_backend_initialize(heap);
        }
        if (result != IMMIX_OK) {
            heap->magic = 0;
            spin_destroy(&heap->lock);
            jvm_free(heap);
            return result;
        }
    }

    *out_heap = heap;
    return IMMIX_OK;
}

void immix_heap_destroy(ImmixHeap *heap) {
    if (!immix_heap_is_valid(heap)) return;

    if (heap->config.backend == IMMIX_BACKEND_BLOCK) {
        immix_block_backend_shutdown(heap);
    }
    heap->magic = 0;
    spin_destroy(&heap->lock);
    jvm_free(heap);
}

const ImmixConfig *immix_heap_config(const ImmixHeap *heap) {
    return immix_heap_is_valid(heap) ? &heap->config : NULL;
}

/* ------------------------------------------------------------------------- */
/* Mutator lifecycle                                                         */
/* ------------------------------------------------------------------------- */

ImmixResult immix_mutator_attach(ImmixHeap *heap,
                                 JavaThreadInfo *thread_info,
                                 ImmixMutator **out_mutator) {
    ImmixMutator *mutator;
    ImmixResult result;

    if (!immix_heap_is_valid(heap) || !thread_info || !out_mutator) {
        return IMMIX_ERR_INVALID_ARGUMENT;
    }
    *out_mutator = NULL;

    mutator = (ImmixMutator *) jvm_calloc((u32) sizeof(ImmixMutator));
    if (!mutator) return IMMIX_ERR_OUT_OF_MEMORY;
    mutator->heap = heap;
    mutator->thread_info = thread_info;

    if (heap->config.backend == IMMIX_BACKEND_BLOCK) {
        result = immix_block_mutator_initialize(mutator);
        if (result != IMMIX_OK) {
            jvm_free(mutator);
            return result;
        }
    }

    spin_lock(&heap->lock);
    mutator->next = heap->mutators;
    heap->mutators = mutator;
    spin_unlock(&heap->lock);

    *out_mutator = mutator;
    return IMMIX_OK;
}

void immix_mutator_flush(ImmixMutator *mutator) {
    if (!mutator || !immix_heap_is_valid(mutator->heap)) return;
    immix_publish_mutator_stats(mutator->heap, mutator);
    if (mutator->heap->config.backend == IMMIX_BACKEND_BLOCK) {
        immix_block_mutator_flush(mutator);
    }
}

void immix_flush_all_mutators(ImmixHeap *heap) {
    ImmixMutator *mutator;

    if (!immix_heap_is_valid(heap)) return;
    /* Only called from the collector with the world stopped: no mutator can
     * attach, detach or advance a cursor while the registry is walked. */
    for (mutator = heap->mutators; mutator; mutator = mutator->next) {
        immix_mutator_flush(mutator);
    }
}

void immix_mutator_detach(ImmixMutator *mutator) {
    ImmixHeap *heap;
    ImmixMutator *cursor;

    if (!mutator) return;
    heap = mutator->heap;
    if (!immix_heap_is_valid(heap)) return;

    immix_publish_mutator_stats(heap, mutator);
    if (heap->config.backend == IMMIX_BACKEND_BLOCK) {
        immix_block_mutator_release(mutator);
    }

    spin_lock(&heap->lock);
    if (heap->mutators == mutator) {
        heap->mutators = mutator->next;
    } else {
        for (cursor = heap->mutators; cursor; cursor = cursor->next) {
            if (cursor->next == mutator) {
                cursor->next = mutator->next;
                break;
            }
        }
    }
    spin_unlock(&heap->lock);

    mutator->heap = NULL;
    mutator->thread_info = NULL;
    jvm_free(mutator);
}

/* ------------------------------------------------------------------------- */
/* Public allocation entry points                                            */
/* ------------------------------------------------------------------------- */

void *immix_alloc(ImmixMutator *mutator,
                  size_t size,
                  ImmixObjectKind kind) {
    ImmixHeap *heap;

    if (!mutator || size == 0 || !immix_heap_is_valid(mutator->heap)) {
        return NULL;
    }
    heap = mutator->heap;
    if (heap->config.backend == IMMIX_BACKEND_MALLOC) {
        return immix_malloc_allocate(mutator, size, kind);
    }
    return immix_block_allocate(mutator, size, kind, IMMIX_FAST);
}

void *immix_alloc_slow(ImmixMutator *mutator,
                       size_t size,
                       ImmixObjectKind kind) {
    if (!mutator || size == 0 || !immix_heap_is_valid(mutator->heap)) {
        return NULL;
    }
    if (mutator->heap->config.backend == IMMIX_BACKEND_MALLOC) {
        return immix_malloc_allocate(mutator, size, kind);
    }
    return immix_block_allocate(mutator, size, kind, IMMIX_SLOW_ASYNC);
}

void *immix_alloc_at_safepoint(ImmixMutator *mutator, size_t size, ImmixObjectKind kind) {
    if (!mutator || !size || !immix_heap_is_valid(mutator->heap)) return NULL;
    if (mutator->heap->config.backend == IMMIX_BACKEND_MALLOC)
        return immix_malloc_allocate(mutator, size, kind);
    return immix_block_allocate(mutator, size, kind, IMMIX_SLOW_SAFEPOINT);
}

void *immix_alloc_large(ImmixMutator *mutator,
                        size_t size,
                        ImmixObjectKind kind) {
    if (!mutator || size == 0 || !immix_heap_is_valid(mutator->heap)) {
        return NULL;
    }
    if (mutator->heap->config.backend == IMMIX_BACKEND_MALLOC) {
        return immix_malloc_allocate(mutator, size, IMMIX_OBJECT_LARGE);
    }
    return immix_block_allocate(mutator, size, kind, IMMIX_SLOW_ASYNC);
}

ImmixResult immix_release(ImmixHeap *heap, void *object, size_t size) {
    size_t aligned_size;

    if (!immix_heap_is_valid(heap) || !object || size == 0) {
        return IMMIX_ERR_INVALID_ARGUMENT;
    }
    if (heap->config.backend != IMMIX_BACKEND_MALLOC) {
        return IMMIX_ERR_INVALID_STATE;
    }

    aligned_size = immix_align_up(size, heap->config.object_alignment);
    if (aligned_size == 0) return IMMIX_ERR_INVALID_ARGUMENT;
    jvm_free(object);
    immix_stats_record_release(heap, aligned_size);
    return IMMIX_OK;
}

/* ------------------------------------------------------------------------- */
/* Collection boundary                                                       */
/* ------------------------------------------------------------------------- */

ImmixResult immix_collection_begin(ImmixHeap *heap,
                                   ImmixCollectionReason reason,
                                   u8 mark_epoch) {
    ImmixChunk *chunk;
    ImmixLargeObject *los;

    if (!immix_heap_is_valid(heap) || mark_epoch == 0) {
        return IMMIX_ERR_INVALID_ARGUMENT;
    }

    spin_lock(&heap->lock);
    if (heap->collecting) {
        spin_unlock(&heap->lock);
        return IMMIX_ERR_INVALID_STATE;
    }
    heap->collecting = 1;
    heap->collection_reason = reason;
    heap->mark_epoch = mark_epoch;
    heap->stats.collection_count++;
    /* MemoryBlock::garbage_mark is only 8-bit and wraps. A LOS record that
     * survived the same epoch 255 cycles ago must not look marked now. */
    for (los = heap->large_objects; los; los = los->next) {
        los->marked_epoch = 0;
    }
    for (chunk = heap->chunks; chunk; chunk = chunk->next) {
        u32 i;
        for (i = 0; i < chunk->block_count; i++) {
            ImmixBlock *b = &chunk->blocks[i];
            b->pinned = 0;
            if (b->state != IMMIX_BLOCK_DECOMMITTED && b->line_marks) {
                memset(b->line_marks, 0, heap->line_bitmap_bytes);
            }
        }
    }
    spin_unlock(&heap->lock);
    return IMMIX_OK;
}

ImmixResult immix_collection_mark(ImmixHeap *heap,
                                  MemoryBlock *object,
                                  size_t object_size) {
    if (!immix_heap_is_valid(heap) || !object || object_size == 0) {
        return IMMIX_ERR_INVALID_ARGUMENT;
    }
    if (!heap->collecting) return IMMIX_ERR_INVALID_STATE;

    /* Malloc backend keeps marks in MemoryBlock::garbage_mark as before. */
    if (heap->config.backend == IMMIX_BACKEND_MALLOC) return IMMIX_OK;
    return immix_block_mark_object(heap, object, object_size, NULL);
}

ImmixResult immix_parallel_mark(ImmixHeap *heap, MemoryBlock *object,
                                size_t object_size, ImmixChunk **hint) {
    return immix_block_mark_object(heap, object, object_size, hint);
}

ImmixResult immix_collection_sweep(ImmixHeap *heap,
                                   const ImmixSweepOps *ops) {
    if (!immix_heap_is_valid(heap) || !ops || !ops->is_live) {
        return IMMIX_ERR_INVALID_ARGUMENT;
    }
    if (!heap->collecting) return IMMIX_ERR_INVALID_STATE;

    if (heap->config.backend == IMMIX_BACKEND_MALLOC) {
        return IMMIX_ERR_UNSUPPORTED;
    }
    return immix_block_sweep(heap, ops);
}

ImmixResult immix_collection_end(ImmixHeap *heap) {
    if (!immix_heap_is_valid(heap)) return IMMIX_ERR_INVALID_ARGUMENT;

    spin_lock(&heap->lock);
    if (!heap->collecting) {
        spin_unlock(&heap->lock);
        return IMMIX_ERR_INVALID_STATE;
    }
    heap->collecting = 0;
    heap->memory_pressure = IMMIX_MEMORY_PRESSURE_NONE;
    heap->stats.allocation_debt = 0;
    spin_unlock(&heap->lock);
    return IMMIX_OK;
}

void immix_collection_abort(ImmixHeap *heap) {
    if (!immix_heap_is_valid(heap)) return;
    spin_lock(&heap->lock);
    heap->collecting = 0;
    spin_unlock(&heap->lock);
}

/* ------------------------------------------------------------------------- */
/* Enumeration / queries / triggers / stats                                  */
/* ------------------------------------------------------------------------- */

ImmixResult immix_visit_objects(ImmixHeap *heap,
                                ImmixObjectVisitor visitor,
                                void *context) {
    if (!immix_heap_is_valid(heap) || !visitor) {
        return IMMIX_ERR_INVALID_ARGUMENT;
    }
    if (heap->config.backend == IMMIX_BACKEND_MALLOC) {
        return IMMIX_ERR_UNSUPPORTED;
    }
    return immix_block_visit_objects(heap, visitor, context);
}

s32 immix_contains(const ImmixHeap *heap, const void *address) {
    if (!immix_heap_is_valid(heap) || !address) return 0;
    if (heap->config.backend == IMMIX_BACKEND_MALLOC) return 0;
    return immix_block_contains(heap, address);
}

s32 immix_is_large_object(const ImmixHeap *heap, const void *object) {
    if (!immix_heap_is_valid(heap) || !object) return 0;
    if (heap->config.backend == IMMIX_BACKEND_MALLOC) return 0;
    return immix_block_is_large_object(heap, object);
}

s32 immix_is_object_start(const ImmixHeap *heap, const void *address) {
    ImmixHeap *mutable_heap;
    ImmixBlock *block;

    if (!immix_heap_is_valid(heap) || !address) return 0;
    if (heap->config.backend == IMMIX_BACKEND_MALLOC) return 0;
    mutable_heap = (ImmixHeap *) heap;
    block = immix_block_of_address(mutable_heap, address);
    if (!block) return 0;
    if (block->state == IMMIX_BLOCK_DECOMMITTED) return 0;
    return immix_start_bit_test(heap, block, (const u8 *) address);
}

s32 immix_debt_is_urgent(const ImmixHeap *heap) {
    ImmixHeap *mutable_heap = (ImmixHeap *) heap;
    if (!immix_heap_is_valid(heap) || heap->config.backend != IMMIX_BACKEND_BLOCK) return 0;
    spin_lock(&mutable_heap->lock);
    s32 urgent = heap->stats.allocation_debt >= IMMIX_URGENT_ALLOCATION_DEBT;
    spin_unlock(&mutable_heap->lock);
    return urgent;
}

/* A high surviving set is not new pressure. Re-arm on another 16 MiB,
 * or halfway through the remaining headroom for small/nearly full heaps.
 * Synchronous allocation failures never pass through this filter. */
s32 immix_pressure_rearmed(u64 baseline, u64 current, u64 trigger, u64 ceiling) {
    if (!trigger || current < trigger) return 0;
    if (baseline < trigger) return 1;
    if (current <= baseline) return 0;
    u64 step = 16ULL * 1024 * 1024;
    if (ceiling) {
        if (current >= ceiling) return 1;
        u64 half = (ceiling - baseline) / 2;
        if (half < step) step = half;
    }
    return current - baseline >= step;
}

s32 immix_should_collect(const ImmixHeap *heap, size_t incoming_bytes) {
    return immix_collection_trigger(heap, incoming_bytes) != IMMIX_GC_NONE;
}

ImmixCollectionReason immix_collection_trigger(const ImmixHeap *heap, size_t incoming_bytes) {
    ImmixHeap *mutable_heap;
    ImmixStats stats;
    ImmixMemoryPressure pressure;
    u64 projected;
    u64 projected_debt;
    u64 debt_target;
    u64 heap_limit;
    u64 trigger;

    if (!immix_heap_is_valid(heap)) return IMMIX_GC_NONE;
    mutable_heap = (ImmixHeap *) heap;
    spin_lock(&mutable_heap->lock);
    stats = heap->stats;
    pressure = heap->memory_pressure;
    heap_limit = (u64) heap->config.heap_limit;
    spin_unlock(&mutable_heap->lock);
    if (pressure != IMMIX_MEMORY_PRESSURE_NONE) return IMMIX_GC_MEMORY_PRESSURE;
    if (stats.allocation_debt >= IMMIX_URGENT_ALLOCATION_DEBT) return IMMIX_GC_URGENT_DEBT;

    debt_target = immix_debt_target(&heap->config, &stats);
    if (debt_target > 0) {
        projected_debt = stats.allocation_debt;
        if ((u64) incoming_bytes > UINT64_MAX - projected_debt ||
            projected_debt + (u64) incoming_bytes >= debt_target) return IMMIX_GC_ALLOCATION_DEBT;
    }

    projected = stats.live_bytes;
    if ((u64) incoming_bytes > UINT64_MAX - projected) return IMMIX_GC_HEAP_OCCUPANCY;
    projected += (u64) incoming_bytes;

    if (heap_limit != 0) {
        /* Debt resets at STW. Subtracting it excludes allocations made
         * while the lazy sweep refines the survivor estimate. */
        u64 baseline = stats.live_bytes > stats.allocation_debt
                       ? stats.live_bytes - stats.allocation_debt : 0;
        trigger = (heap_limit / 100u) * heap->config.gc_trigger_percent;
        trigger += ((heap_limit % 100u) * heap->config.gc_trigger_percent) / 100u;
        if (immix_pressure_rearmed(baseline, projected, trigger, heap_limit))
            return IMMIX_GC_HEAP_OCCUPANCY;
    }
    return IMMIX_GC_NONE;
}

void immix_notify_memory_pressure(ImmixHeap *heap,
                                  ImmixMemoryPressure pressure) {
    if (!immix_heap_is_valid(heap)) return;
    if (pressure < IMMIX_MEMORY_PRESSURE_NONE ||
        pressure > IMMIX_MEMORY_PRESSURE_CRITICAL) return;

    spin_lock(&heap->lock);
    if (pressure > heap->memory_pressure ||
        pressure == IMMIX_MEMORY_PRESSURE_NONE) {
        heap->memory_pressure = pressure;
    }
    spin_unlock(&heap->lock);
    if (pressure != IMMIX_MEMORY_PRESSURE_NONE && heap->jvm) immix_wake_collector(heap);
}

ImmixResult immix_trim(ImmixHeap *heap, size_t target_committed_bytes) {
    if (!immix_heap_is_valid(heap)) return IMMIX_ERR_INVALID_ARGUMENT;
    if (heap->config.backend == IMMIX_BACKEND_MALLOC) {
        return IMMIX_ERR_UNSUPPORTED;
    }
    return immix_block_trim(heap, target_committed_bytes);
}

ImmixResult immix_set_heap_limit(ImmixHeap *heap, size_t heap_limit) {
    if (!immix_heap_is_valid(heap)) return IMMIX_ERR_INVALID_ARGUMENT;
    if (heap_limit != 0 && heap_limit < heap->config.block_size) {
        return IMMIX_ERR_INVALID_ARGUMENT;
    }

    spin_lock(&heap->lock);
    if (heap_limit != 0 && (u64) heap_limit < heap->managed_capacity_bytes) {
        spin_unlock(&heap->lock);
        return IMMIX_ERR_INVALID_ARGUMENT;
    }
    heap->config.heap_limit = heap_limit;
    spin_unlock(&heap->lock);
    return IMMIX_OK;
}

/* All budget calculations and the two-part Java accounting update run
 * under heap->lock. Native allocations can still change independently. */
static u64 immix_budget_locked(ImmixHeap *heap) {
    MiniJVM *jvm = heap->jvm;
    if (!jvm || jvm->max_vm_memory <= 0) return heap->config.heap_limit;
    u64 ceiling = (u64) jvm->max_vm_memory;
#if __JVM_PRI_ALLOC__
    u64 tracked = pri_alloc_get_live_bytes();
    u64 native = tracked > heap->java_tracked ? tracked - heap->java_tracked : 0;
    ceiling = native < ceiling ? ceiling - native : 0;
#endif
    return ceiling > SIZE_MAX ? SIZE_MAX : ceiling;
}

static void immix_publish_limit_locked(ImmixHeap *heap, u64 next) {
    heap->config.heap_limit = (size_t) next;
    heap->jvm->max_heap_size = (s64) next;
#if __JVM_PRI_ALLOC__
    pri_alloc_set_max_size((size_t) next);
#endif
}

void immix_adjust_after_gc(ImmixHeap *heap, const ImmixStats *stats,
                           ImmixCollectionReason reason, size_t requested) {
    const u64 unit = 1024 * 1024;
    u64 used = stats->live_bytes;
    spin_lock(&heap->lock);
#if __JVM_PRI_ALLOC__
    if (used > heap->java_tracked)
        pri_alloc_account_allocation((size_t) (used - heap->java_tracked));
    else if (used < heap->java_tracked)
        pri_alloc_account_free((size_t) (heap->java_tracked - used));
    heap->java_tracked = used;
#endif
    u64 limit = heap->config.heap_limit;
    u64 ceiling = immix_budget_locked(heap);
    if (reason == IMMIX_GC_HEAP_LIMIT) {
        if (used < heap->managed_capacity_bytes) used = heap->managed_capacity_bytes;
        used = requested > UINT64_MAX - used ? UINT64_MAX : used + requested;
    }
    if (limit && limit < ceiling && used >= limit - limit / 20) {
        /* Preserve the 95% trigger, 20% growth and 80% target occupancy. */
        if (used > ceiling) used = ceiling;
        u64 next = limit + (limit + 4) / 5;
        u64 fit = used + (used + 3) / 4;
        if (fit > next) next = fit;
        next = (next + unit - 1) / unit * unit;
        if (next > ceiling) next = ceiling;
        immix_publish_limit_locked(heap, next);
    }
    spin_unlock(&heap->lock);
}

void immix_get_stats(const ImmixHeap *heap, ImmixStats *out_stats) {
    ImmixHeap *mutable_heap;
    ImmixChunk *chunk;
    ImmixMutator *mutator;
    u32 decommitted = 0;
    u32 chunk_count = 0;
    u32 active = 0;

    if (!out_stats) return;
    memset(out_stats, 0, sizeof(ImmixStats));
    if (!immix_heap_is_valid(heap)) return;

    mutable_heap = (ImmixHeap *) heap;
    spin_lock(&mutable_heap->lock);
    for (mutator = heap->mutators; mutator; mutator = mutator->next) {
        if (mutator->block) active++;
    }
    for (chunk = heap->chunks; chunk; chunk = chunk->next) {
        u32 i;
        chunk_count++;
        for (i = 0; i < chunk->block_count; i++) {
            if (chunk->blocks[i].state == IMMIX_BLOCK_DECOMMITTED) decommitted++;
        }
    }
    *out_stats = heap->stats;
    out_stats->managed_capacity_bytes = heap->managed_capacity_bytes;
    out_stats->chunk_count = chunk_count;
    out_stats->free_block_count = heap->free_blocks.count;
    out_stats->recyclable_block_count = heap->recyclable_blocks.count;
    for (u32 i = 0; i < IMMIX_GAP_BINS; i++)
        out_stats->recyclable_block_count += heap->gap_blocks[i].count;
    out_stats->active_block_count = active;
    out_stats->full_block_count = heap->full_blocks.count;
    out_stats->decommitted_block_count = decommitted;
    spin_unlock(&mutable_heap->lock);
}

/* Per-type header sanity for objects living in Immix storage: the header
 * must be big enough for its kind and, for arrays, length/width/heap_size
 * must be consistent. Classes never live in Immix blocks/LOS. */
static int immix_object_header_valid(const MemoryBlock *mb, s32 allow_forwarded) {
    u8 tag = mb->gcflag & GCFLAG_WORD_MASK;
    if (tag == GCWORD_RESERVED || (tag == GCWORD_FORWARDED && !allow_forwarded)) return 0;
    if (mb->type == MEM_TYPE_INS) {
        s32 required;
        if (!mb->clazz || mb->clazz->field_instance_len < 0) return 0;
        required = jvm_instance_alloc_size(mb->clazz);
        return required >= 0 && mb->heap_size >= required;
    }
    if (mb->type == MEM_TYPE_ARR) {
        if (mb->clazz == NULL) return 0;
        if ((size_t) mb->heap_size < (size_t) JVM_ARRAY_HEADER_SIZE) return 0;
        s32 length = jarray_length((Instance *) mb);
        if (mb->arr_type_index >= DATATYPE_COUNT) return 0;
        s32 width = DATA_TYPE_BYTES[mb->arr_type_index];
        if (length < 0 || width <= 0) return 0;
        if ((s64) mb->heap_size < (s64) JVM_ARRAY_HEADER_SIZE + (s64) width * length) return 0;
        return 1;
    }
    return 0;
}

static int immix_large_object_valid(const ImmixLargeObject *los) {
    const MemoryBlock *mb;
    ImmixObjectKind expected_kind;
    if (!los || !los->address || los->size == 0) return 0;
    mb = (const MemoryBlock *) los->address;
    if (mb->heap_size <= 0 || (size_t) mb->heap_size > los->size ||
        !immix_object_header_valid(mb, 0)) return 0;
    expected_kind = mb->type == MEM_TYPE_ARR
                    ? IMMIX_OBJECT_ARRAY : IMMIX_OBJECT_INSTANCE;
    return (ImmixObjectKind) los->kind == expected_kind ||
           (ImmixObjectKind) los->kind == IMMIX_OBJECT_LARGE;
}

static s32 immix_gap_verify(const ImmixHeap *heap, ImmixBlock *block);

ImmixResult immix_verify(const ImmixHeap *heap) {
    ImmixChunk *chunk;
    ImmixLargeObject *los;

    if (!immix_heap_is_valid(heap)) return IMMIX_ERR_INVALID_ARGUMENT;
    if (immix_validate_config(&heap->config) != IMMIX_OK) {
        return IMMIX_ERR_INVALID_STATE;
    }
    if (heap->config.backend == IMMIX_BACKEND_MALLOC) return IMMIX_OK;

    /* Block-level invariants: object starts are aligned, in bounds, ordered. */
    for (chunk = heap->chunks; chunk; chunk = chunk->next) {
        u32 i;
        for (i = 0; i < chunk->block_count; i++) {
            ImmixBlock *b = &chunk->blocks[i];
            const u8 *prev_end = b->start;
            u32 bit;
            ImmixStartBitIterator iterator = {0};
            if (b->state == IMMIX_BLOCK_DECOMMITTED) continue;
            if (b->exact && !immix_gap_verify(heap, b)) return IMMIX_ERR_INVALID_STATE;
            while (immix_start_bit_iterator_next(heap, b, &iterator, &bit)) {
                const u8 *addr = b->start +
                                 ((size_t) bit << heap->object_alignment_shift);
                MemoryBlock *mb = (MemoryBlock *) addr;
                if ((size_t) (addr - b->start) + sizeof(MemoryBlock) > heap->config.block_size)
                    return IMMIX_ERR_INVALID_STATE;
                size_t size = immix_block_aligned_size_at_start_bit(
                        heap, bit, mb->heap_size);
                if (!size ||
                    (heap->config.enable_validation && !immix_object_header_valid(mb, 0))) {
                    jvm_printf("[IMMIX] verify: invalid object header %p block=%p\n",
                               addr, b->start);
                    return IMMIX_ERR_INVALID_STATE;
                }
                if (addr < prev_end) {
                    jvm_printf("[IMMIX] verify: overlapping start %p < %p block=%p\n",
                               addr, prev_end, b->start);
                    return IMMIX_ERR_INVALID_STATE;
                }
                prev_end = addr + size;
            }
        }
    }
    for (los = heap->large_objects; los; los = los->next) {
        if (!immix_large_object_valid(los)) {
            jvm_printf("[IMMIX] verify: invalid large object header %p\n", los->address);
            return IMMIX_ERR_INVALID_STATE;
        }
    }
    return IMMIX_OK;
}

const c8 *immix_result_string(ImmixResult result) {
    switch (result) {
        case IMMIX_OK:
            return "ok";
        case IMMIX_ERR_INVALID_ARGUMENT:
            return "invalid argument";
        case IMMIX_ERR_OUT_OF_MEMORY:
            return "out of memory";
        case IMMIX_ERR_UNSUPPORTED:
            return "unsupported";
        case IMMIX_ERR_INVALID_STATE:
            return "invalid state";
        case IMMIX_ERR_NOT_IMPLEMENTED:
            return "not implemented";
        case IMMIX_ERR_VISITOR_STOPPED:
            return "visitor stopped";
        default:
            return "unknown immix result";
    }
}

void immix_write_barrier_post(ImmixHeap *heap,
                              MemoryBlock *owner,
                              __refer *slot,
                              __refer value) {
    /* Full-heap collector; Sticky Immix will dirty a card here. */
    (void) heap;
    (void) owner;
    (void) slot;
    (void) value;
}

void immix_write_barrier_range(ImmixHeap *heap,
                               MemoryBlock *owner,
                               __refer *first_slot,
                               size_t slot_count) {
    (void) heap;
    (void) owner;
    (void) first_slot;
    (void) slot_count;
}

/* ------------------------------------------------------------------------- */
/* Phase-B block backend                                                     */
/* ------------------------------------------------------------------------- */

static ImmixResult immix_block_backend_initialize(ImmixHeap *heap) {
    /*
     * Reserve only virtual address space and side metadata here. Physical
     * pages are still committed one block at a time when the GC thread first
     * needs the reserve.
     */
    ImmixResult result = IMMIX_OK;
    if (heap->config.emergency_reserve_size != 0) {
        spin_lock(&heap->lock);
        result = immix_chunk_create(heap,
                                    heap->config.emergency_reserve_size, 1);
        spin_unlock(&heap->lock);
    }
    return result;
}

static void immix_block_backend_shutdown(ImmixHeap *heap) {
    ImmixChunk *chunk = heap->chunks;
    ImmixLargeObject *los = heap->large_objects;

    while (los) {
        ImmixLargeObject *next = los->next;
        heap->platform.release(heap->platform.context, los->reservation,
                               los->reserved_size);
        jvm_free(los);
        los = next;
    }
    heap->large_objects = NULL;
    memset(heap->large_object_buckets, 0, sizeof(heap->large_object_buckets));

    while (chunk) {
        ImmixChunk *next = chunk->next;
        heap->platform.release(heap->platform.context, chunk->reservation,
                               chunk->reserved_size);
        if (chunk->metadata) jvm_free(chunk->metadata);
        if (chunk->blocks) jvm_free(chunk->blocks);
        jvm_free(chunk);
        chunk = next;
    }
    heap->chunks = NULL;
    heap->chunk_lookup_hint = NULL;
    jvm_free(heap->chunk_index);
    heap->chunk_index = NULL;
    heap->chunk_index_count = 0;
    heap->chunk_index_capacity = 0;
    heap->managed_capacity_bytes = 0;
    memset(&heap->free_blocks, 0, sizeof(ImmixBlockList));
    memset(&heap->recyclable_blocks, 0, sizeof(ImmixBlockList));
    memset(&heap->active_blocks, 0, sizeof(ImmixBlockList));
    memset(&heap->full_blocks, 0, sizeof(ImmixBlockList));
    memset(&heap->collecting_blocks, 0, sizeof(ImmixBlockList));
}

static ImmixResult immix_chunk_create(ImmixHeap *heap, size_t chunk_bytes,
                                      s32 emergency) {
    ImmixChunk *chunk;
    void *reservation;
    uintptr_t aligned_base;
    size_t reserve_total;
    size_t usable;
    size_t metadata_per_block;
    size_t metadata_size;
    u32 block_count;
    u32 i;

    /* Caller holds heap->lock (only the allocation slow path grows the heap). */
    if (heap->config.heap_limit != 0) {
        size_t allowed;
        u64 budget = immix_budget_locked(heap);
        if (budget > heap->config.heap_limit) budget = heap->config.heap_limit;
        if (heap->managed_capacity_bytes >= budget) {
            return IMMIX_ERR_OUT_OF_MEMORY;
        }
        allowed = (size_t) (budget -
                            heap->managed_capacity_bytes);
        allowed = allowed - (allowed % heap->config.block_size);
        if (allowed < heap->config.block_size) return IMMIX_ERR_OUT_OF_MEMORY;
        if (chunk_bytes > allowed) chunk_bytes = allowed;
    }
    chunk_bytes -= chunk_bytes % heap->config.block_size;
    if (chunk_bytes < heap->config.block_size ||
        chunk_bytes > SIZE_MAX - (heap->config.block_size - 1u) ||
        chunk_bytes / heap->config.block_size > UINT32_MAX) {
        return IMMIX_ERR_OUT_OF_MEMORY;
    }
    if (heap->chunk_index_count == UINT32_MAX ||
        immix_chunk_index_reserve(heap, heap->chunk_index_count + 1u) != IMMIX_OK) {
        return IMMIX_ERR_OUT_OF_MEMORY;
    }

    chunk = (ImmixChunk *) jvm_calloc((u32) sizeof(ImmixChunk));
    if (!chunk) return IMMIX_ERR_OUT_OF_MEMORY;

    /* Alignment slack is address space only and must never become an extra block. */
    reserve_total = chunk_bytes + heap->config.block_size - 1u;
    reservation = heap->platform.reserve(heap->platform.context, reserve_total,
                                         heap->config.block_size);
    if (!reservation) {
        jvm_free(chunk);
        return IMMIX_ERR_OUT_OF_MEMORY;
    }
    aligned_base = immix_align_up((uintptr_t) reservation, heap->config.block_size);
    block_count = (u32) (chunk_bytes / heap->config.block_size);
    usable = chunk_bytes;
    if (aligned_base == 0 || block_count == 0 ||
        aligned_base > (uintptr_t) reservation + reserve_total - usable) {
        heap->platform.release(heap->platform.context, reservation, reserve_total);
        jvm_free(chunk);
        return IMMIX_ERR_OUT_OF_MEMORY;
    }

    if ((size_t) block_count > UINT_MAX / sizeof(ImmixBlock)) {
        heap->platform.release(heap->platform.context, reservation, reserve_total);
        jvm_free(chunk);
        return IMMIX_ERR_OUT_OF_MEMORY;
    }
    chunk->blocks = (ImmixBlock *) jvm_calloc((u32) ((size_t) block_count *
                                                      sizeof(ImmixBlock)));
    if (!chunk->blocks) {
        heap->platform.release(heap->platform.context, reservation, reserve_total);
        jvm_free(chunk);
        return IMMIX_ERR_OUT_OF_MEMORY;
    }

    /* Align each block's line words even for tiny object-start bitmaps. */
    metadata_per_block = (size_t) heap->line_bitmap_bytes * 2u +
                         immix_align_up(heap->start_bitmap_bytes, sizeof(u32));
    if ((size_t) block_count > SIZE_MAX / metadata_per_block ||
        (metadata_size = (size_t) block_count * metadata_per_block) > UINT_MAX) {
        heap->platform.release(heap->platform.context, reservation, reserve_total);
        jvm_free(chunk->blocks);
        jvm_free(chunk);
        return IMMIX_ERR_OUT_OF_MEMORY;
    }
    chunk->metadata = (u8 *) jvm_calloc((u32) metadata_size);
    if (!chunk->metadata) {
        heap->platform.release(heap->platform.context, reservation, reserve_total);
        jvm_free(chunk->blocks);
        jvm_free(chunk);
        return IMMIX_ERR_OUT_OF_MEMORY;
    }
    chunk->metadata_size = metadata_size;
    chunk->emergency = emergency ? 1 : 0;

    chunk->reservation = reservation;
    chunk->block_base = (u8 *) aligned_base;
    chunk->reserved_size = reserve_total;
    chunk->committed_size = 0;
    chunk->block_count = block_count;

    for (i = 0; i < block_count; i++) {
        ImmixBlock *b = &chunk->blocks[i];
        u32 bytes = heap->line_bitmap_bytes;
        u8 *metadata = chunk->metadata + (size_t) i * metadata_per_block;
        b->chunk = chunk;
        b->index_in_chunk = i;
        b->start = chunk->block_base + (size_t) i * heap->config.block_size;
        b->line_marks = (u32 *) metadata;
        b->line_state = (u32 *) (metadata + bytes);
        b->object_starts = metadata + (size_t) bytes * 2u;
    }

    for (i = 0; i < block_count; i++) {
        ImmixBlock *b = &chunk->blocks[i];
        /* Reserve a chunk for compact metadata/address management, but commit
         * Java pages one block at a time on first acquisition. On Windows this
         * changes the physical commit granularity from 1 MiB to 32 KiB. */
        b->state = IMMIX_BLOCK_DECOMMITTED;
        b->decommitted = 1;
        b->free_line_count = heap->lines_per_block;
        b->best_hole_line = 0;
        b->best_hole_lines = (u16) heap->lines_per_block;
        immix_block_list_push(&heap->free_blocks, b);
    }
    chunk->next = heap->chunks;
    heap->chunks = chunk;
    immix_chunk_index_insert(heap, chunk);
    heap->stats.reserved_bytes += reserve_total;
    heap->stats.metadata_bytes += metadata_size;
    heap->managed_capacity_bytes += usable;
    return IMMIX_OK;
}

/* Return completely empty chunks to the OS when LOS needs hard-limit room.
 * Without this transfer, an old but empty block chunk permanently consumes
 * the heap capacity and can cause a false OOME for a later large object. */
static void immix_release_empty_chunks_for(ImmixHeap *heap, size_t incoming_bytes) {
    ImmixChunk **link = &heap->chunks;

    while (*link && heap->config.heap_limit != 0 &&
           (heap->managed_capacity_bytes > (u64) heap->config.heap_limit ||
            (u64) incoming_bytes > (u64) heap->config.heap_limit -
                                    heap->managed_capacity_bytes)) {
        ImmixChunk *chunk = *link;
        size_t usable = (size_t) chunk->block_count * heap->config.block_size;
        u32 i;
        s32 empty = 1;

        /* The GC reserve must not be converted into ordinary LOS capacity. */
        if (chunk->emergency) {
            link = &chunk->next;
            continue;
        }

        for (i = 0; i < chunk->block_count; i++) {
            ImmixBlockState state = chunk->blocks[i].state;
            /* A lazy-swept block still sits in pending_sweep_blocks; freeing
             * its chunk here would leave that list dangling. */
            if ((state != IMMIX_BLOCK_FREE && state != IMMIX_BLOCK_DECOMMITTED) ||
                chunk->blocks[i].pending_obj_sweep) {
                empty = 0;
                break;
            }
        }
        if (!empty) {
            link = &chunk->next;
            continue;
        }

        for (i = 0; i < chunk->block_count; i++) {
            immix_block_list_unlink(&heap->free_blocks, &chunk->blocks[i]);
        }
        *link = chunk->next;
        immix_chunk_index_remove(heap, chunk);
        if (heap->chunk_lookup_hint == chunk) heap->chunk_lookup_hint = NULL;
        heap->stats.reserved_bytes -= (u64) chunk->reserved_size;
        heap->stats.committed_bytes -= (u64) chunk->committed_size;
        heap->stats.metadata_bytes -= (u64) chunk->metadata_size;
        heap->managed_capacity_bytes -= (u64) usable;
        heap->platform.release(heap->platform.context, chunk->reservation,
                               chunk->reserved_size);
        jvm_free(chunk->metadata);
        jvm_free(chunk->blocks);
        jvm_free(chunk);
    }
}

/* The final word's padding stays zero. Search results are clamped to the
 * real line count, so complementing a word cannot expose phantom holes. */
static inline u32 immix_next_line(const u32 *map, u32 n, u32 from, u32 invert) {
    if (from >= n) return n;
    u32 base = from & ~31u;
    u32 bits = (map[base >> 5] ^ invert) & (UINT32_MAX << (from & 31));
    while (!bits) {
        base += 32;
        if (base >= n) return n;
        bits = map[base >> 5] ^ invert;
    }
    u32 pos = base + immix_ctz64(bits);
    return pos < n ? pos : n;
}

static inline u32 immix_live_lines(const ImmixHeap *heap, const u32 *map) {
    u32 count = 0;
    for (u32 i = 0; i < heap->line_bitmap_bytes / sizeof(u32); i++) {
        u32 v = map[i];
        /* Portable popcount without requiring POPCNT on older x86 hosts. */
        v -= (v >> 1) & 0x55555555u;
        v = (v & 0x33333333u) + ((v >> 2) & 0x33333333u);
        count += (((v + (v >> 4)) & 0x0f0f0f0fu) * 0x01010101u) >> 24;
    }
    return count;
}

static inline void immix_set_lines(u32 *map, u32 first, u32 last, int parallel) {
    u32 mask = UINT32_MAX << (first & 31);
    for (u32 i = first >> 5; i <= (last >> 5); i++) {
        if (i == (last >> 5)) mask &= UINT32_MAX >> (31 - (last & 31));
        if (parallel) {
            /* Different objects can cover the same line or different bits
             * of the same word. Only the parallel mark phase shares writes. */
            u32 old = (u32) ATOMIC_LOAD_ACQUIRE32(&map[i]);
            while ((old & mask) != mask && !ATOMIC_CAS(&map[i], old, old | mask))
                old = (u32) ATOMIC_LOAD_ACQUIRE32(&map[i]);
        } else {
            map[i] |= mask;
        }
        mask = UINT32_MAX;
    }
}

static s32 immix_find_hole(ImmixHeap *heap, ImmixBlock *block,
                           u32 from_line, size_t need_bytes,
                           u32 *out_first_line, u32 *out_last_line) {
    u32 n = heap->lines_per_block;
    u32 need = (u32) ((need_bytes + heap->config.line_size - 1) >> heap->line_size_shift);
    while (from_line < n) {
        u32 start = immix_next_line(block->line_state, n, from_line, UINT32_MAX);
        if (n - start < need) break;
        u32 end = immix_next_line(block->line_state, n, start, 0);
        if (end - start >= need) {
            *out_first_line = start;
            *out_last_line = end - 1; /* use the whole run for bump allocation */
            return 1;
        }
        from_line = end + 1;
    }
    return 0;
}

static u32 immix_count_free_lines(ImmixHeap *heap, ImmixBlock *block) {
    return heap->lines_per_block - immix_live_lines(heap, block->line_state);
}

static void immix_block_update_best_hole(ImmixHeap *heap, ImmixBlock *block) {
    u32 n = heap->lines_per_block, best = 0, pos = 0;
    block->best_hole_line = 0;
    if (block->free_line_count == n) best = n;
    while (best < block->free_line_count && pos < n - best) {
        u32 start = immix_next_line(block->line_state, n, pos, UINT32_MAX);
        if (n - start <= best) break;
        u32 end = immix_next_line(block->line_state, n, start, 0);
        if (end - start > best) {
            best = end - start;
            block->best_hole_line = (u16) start;
        }
        pos = end + 1;
    }
    block->best_hole_lines = (u16) best;
}

/* The slot and byte maps are disjoint. Neither the marker nor object-start
 * enumeration reads line_state. Only the owner (or quarantined sweep) writes
 * the index and the linked nodes in reclaimed object storage. */
static inline ImmixGapIndex *immix_gap_index(ImmixBlock *b) {
    return (ImmixGapIndex *)(void *) b->line_state;
}

static inline u32 immix_high_bit(u32 value) {
#if defined(_MSC_VER)
    unsigned long bit;
    _BitScanReverse(&bit, value);
    return (u32) bit;
#elif defined(__GNUC__) || defined(__clang__)
    return 31u - (u32) __builtin_clz(value);
#else
    u32 bit = 0;
    while (value >>= 1) bit++;
    return bit;
#endif
}

static inline u32 immix_gap_bin(u32 bytes) {
    return bytes < 128 ? (bytes >> 3) - 2u : 7u + immix_high_bit(bytes);
}

static inline ImmixGap *immix_gap_at(ImmixBlock *b, u32 offset) {
    return (ImmixGap *)(void *) (b->start + offset);
}

static inline void immix_gap_add(ImmixBlock *b, u32 start, u32 size, u32 first_line) {
    if (size < IMMIX_GAP_MIN) return;
    ImmixGapIndex *index = immix_gap_index(b);
    u32 bin = immix_gap_bin(size), flag = 1u << bin;
    ImmixGap *gap = immix_gap_at(b, start);
    gap->size = (u16) size;
    gap->first_line = (u16) first_line;
    gap->next = (index->mask & flag) ? index->heads[bin] : IMMIX_GAP_END;
    index->heads[bin] = (u16) start;
    index->mask |= flag;
}

/* For the trace, count only the part of the allocated prefix outside the
 * original whole-line interval. Retiring a suffix must not count an earlier
 * split of an originally free line as new subline capacity. */
static void immix_gap_retire(ImmixMutator *m, s32 keep_tail) {
    ImmixBlock *b = m->block;
    u32 start = (u32) (m->hole_start - b->start);
    u32 end = (u32) (m->cursor - b->start);
    u32 limit = (u32) (m->limit - b->start);
    u32 lo = start > m->gap_first_line ? start : m->gap_first_line;
    u32 hi = limit & ~63u;
    if (hi > end) hi = end;
    m->gap_used += end - start;
    m->gap_subline += end - start - (hi > lo ? hi - lo : 0);
    if (keep_tail) immix_gap_add(b, end, limit - end, m->gap_first_line);
}

/* Under heap->lock, once per block or when retiring an active index at STW. */
static void immix_gap_finish(ImmixMutator *m, s32 keep_tail) {
    immix_gap_retire(m, keep_tail);
    m->heap->stats.exact_reused_bytes += m->gap_used;
    m->heap->stats.exact_subline_bytes += m->gap_subline;
    m->gap_used = m->gap_subline = 0;
}

/* First fit within the smallest suitable bucket. Only the first candidate
 * bucket can contain undersized nodes. A miss leaves the current hole intact
 * so a fast-path miss followed by a slow retry cannot publish it twice. */
static s32 immix_gap_take(ImmixMutator *m, ImmixBlock *b, u32 need) {
    ImmixGapIndex *index = immix_gap_index(b);
    u32 bin = immix_gap_bin(need < IMMIX_GAP_MIN ? (u32) IMMIX_GAP_MIN : need);
    u32 mask = index->mask & (UINT32_MAX << bin);
    while (mask) {
        bin = immix_ctz64(mask);
        u16 *link = &index->heads[bin];
        while (*link != IMMIX_GAP_END) {
            u32 offset = *link;
            ImmixGap *gap = immix_gap_at(b, offset);
            if (gap->size >= need) {
                *link = gap->next;
                if (index->heads[bin] == IMMIX_GAP_END) index->mask &= ~(1u << bin);
                if (m->block) immix_gap_retire(m, 1);
                m->block = b;
                m->cursor = m->hole_start = b->start + offset;
                m->limit = m->cursor + gap->size;
                m->gap_first_line = gap->first_line;
                return 1;
            }
            link = &gap->next;
        }
        mask &= mask - 1;
    }
    return 0;
}

/* Each block belongs to only one intrusive list. Never feed these blocks to
 * the whole-line search, including blocks with no complete free lines. */
static void immix_gap_publish(ImmixHeap *heap, ImmixBlock *b) {
    ImmixGapIndex *index = immix_gap_index(b);
    if (!index->mask) {
        b->state = IMMIX_BLOCK_FULL;
        immix_block_list_push(&heap->full_blocks, b);
        return;
    }
    u32 bin = immix_high_bit(index->mask);
    u16 offset = index->heads[bin];
    u16 largest = 0;
    do {
        ImmixGap *gap = immix_gap_at(b, offset);
        if (gap->size > largest) largest = gap->size;
        offset = gap->next;
    } while (bin >= 14 && offset != IMMIX_GAP_END);
    b->max_gap = largest;
    b->state = IMMIX_BLOCK_RECYCLABLE;
    immix_block_list_push(&heap->gap_blocks[bin], b);
    heap->gap_mask |= 1u << bin;
}

static s32 immix_gap_acquire(ImmixHeap *heap, ImmixMutator *m, u32 need) {
    u32 min_bin = immix_gap_bin(need < IMMIX_GAP_MIN ? (u32) IMMIX_GAP_MIN : need);
    u32 mask = heap->gap_mask & (UINT32_MAX << min_bin);
    while (mask) {
        /* Keep the owner supplied across changes in allocation size. */
        u32 bin = immix_high_bit(mask);
        ImmixBlockList *list = &heap->gap_blocks[bin];
        ImmixBlock *b = list->head;
        while (b && b->max_gap < need) b = b->next;
        if (b && immix_gap_take(m, b, need)) {
            immix_block_list_unlink(list, b);
            if (!list->head) heap->gap_mask &= ~(1u << bin);
            b->state = IMMIX_BLOCK_ACTIVE;
            return 1;
        }
        mask &= ~(1u << bin);
    }
    return 0;
}

/* Diagnostic only. Called on a quarantined block or with the world parked
 * and all cursors published. Compare occupied 8-byte slots against every
 * chain, including a split tail still owned by the allocator. */
static s32 immix_gap_verify(const ImmixHeap *heap, ImmixBlock *b) {
    u8 slots[4096] = {0};
    ImmixGapIndex *index = immix_gap_index(b);
    ImmixStartBitIterator it = {0};
    u32 bit, max_gap = 0;
    if (index->mask >> IMMIX_GAP_BINS) return 0;
    while (immix_start_bit_iterator_next(heap, b, &it, &bit)) {
        if (bit * 8u > 32768 - sizeof(MemoryBlock)) return 0;
        MemoryBlock *mb = (MemoryBlock *)(void *) (b->start + bit * 8u);
        size_t size = immix_block_aligned_size_at_start_bit(heap, bit, mb->heap_size);
        if (!size || slots[bit]) return 0;
        memset(slots + bit, 1, size >> 3);
    }
    if (b->state == IMMIX_BLOCK_ACTIVE) {
        uintptr_t cursor = (uintptr_t) b->pub_cursor, limit = (uintptr_t) b->pub_limit;
        if (!cursor || !limit || cursor < (uintptr_t) b->start || limit < cursor ||
            limit > (uintptr_t) b->start + 32768 || ((cursor | limit) & 7u))
            return 0;
        for (u8 *p = b->pub_cursor; p < b->pub_limit; p += 8) {
            if (slots[(p - b->start) >> 3]++) return 0;
        }
    }
    for (u32 mask = index->mask; mask; mask &= mask - 1) {
        u32 bin = immix_ctz64(mask);
        u16 pos = index->heads[bin];
        if (pos == IMMIX_GAP_END) return 0;
        while (pos != IMMIX_GAP_END) {
            if (pos >= 32768 || (pos & 7u) || slots[pos >> 3]) return 0;
            ImmixGap *gap = immix_gap_at(b, pos);
            if (gap->size < IMMIX_GAP_MIN || (gap->size & 7u) || pos + gap->size > 32768 ||
                immix_gap_bin(gap->size) != bin || (gap->first_line & 63u) ||
                gap->first_line > ((pos + 63u) & ~63u)) return 0;
            for (u32 i = pos; i < (u32) pos + gap->size; i += 8) {
                if (slots[i >> 3]++) return 0;
            }
            if (gap->size > max_gap) max_gap = gap->size;
            pos = gap->next;
        }
    }
    if (!b->pending_obj_sweep && b->state == IMMIX_BLOCK_RECYCLABLE && b->max_gap != max_gap)
        return 0;
    u32 unused = 0;
    for (u32 i = 0; i < 4096; i++) {
        unused = slots[i] ? 0 : unused + 8;
        if (unused >= IMMIX_GAP_MIN) return 0;
    }
    return 1;
}

/* Marks the allocated prefix of the mutator's hole LIVE; the tail stays FREE. */
static void immix_block_publish_prefix(ImmixHeap *heap, ImmixMutator *mutator) {
    ImmixBlock *block = mutator->block;

    if (!block) return;
    if (mutator->cursor > mutator->hole_start) {
        u32 first = immix_line_of(heap, block->start, mutator->hole_start);
        u32 last = immix_line_of(heap, block->start, mutator->cursor - 1);
        immix_set_lines(block->line_state, first, last, 0);
    }
}

static void immix_block_classify_released(ImmixHeap *heap, ImmixBlock *block) {
    block->free_line_count = immix_count_free_lines(heap, block);
    immix_block_update_best_hole(heap, block);
    if (block->free_line_count == 0) {
        block->state = IMMIX_BLOCK_FULL;
        immix_block_list_push(&heap->full_blocks, block);
    } else if (block->free_line_count == heap->lines_per_block) {
        block->state = IMMIX_BLOCK_FREE;
        immix_block_list_push(&heap->free_blocks, block);
    } else {
        block->state = IMMIX_BLOCK_RECYCLABLE;
        immix_block_list_push(&heap->recyclable_blocks, block);
    }
}

/* Gives the current block back to the heap lists. Caller holds heap->lock. */
static void immix_block_release_current(ImmixHeap *heap, ImmixMutator *mutator) {
    ImmixBlock *block = mutator->block;

    if (!block) return;
    if (block->exact) {
        immix_gap_finish(mutator, 1);
        immix_gap_publish(heap, block);
    } else {
        immix_block_publish_prefix(heap, mutator);
        immix_block_classify_released(heap, block);
    }
    block->pub_cursor = NULL;
    block->pub_limit = NULL;
    mutator->block = NULL;
    mutator->cursor = NULL;
    mutator->limit = NULL;
    mutator->hole_start = NULL;
}

/* Pops a recyclable or free block with a hole of at least aligned_size. */
static s32 immix_block_try_acquire(ImmixHeap *heap, ImmixMutator *mutator,
                                   size_t aligned_size) {
    ImmixBlock *scan;
    u32 first_line = 0, last_line = 0;
    s32 gc_thread = mutator->thread_info &&
                    mutator->thread_info->type == THREAD_TYPE_GC;

    if (heap->gap_mask && immix_gap_acquire(heap, mutator, (u32) aligned_size)) return 1;

    /* 1. Recyclable block whose cached largest hole can hold the request.
     * Lazy-swept blocks stay quarantined until their dead starts are cleared. */
    scan = heap->recyclable_blocks.head;
    while (scan) {
        ImmixBlock *next = scan->next;
        if ((gc_thread || !scan->chunk->emergency) &&
            !scan->pending_obj_sweep &&
            (size_t) scan->best_hole_lines * heap->config.line_size >= aligned_size &&
            immix_find_hole(heap, scan, 0, aligned_size, &first_line, &last_line)) {
            immix_block_list_unlink(&heap->recyclable_blocks, scan);
            scan->state = IMMIX_BLOCK_ACTIVE;
            mutator->block = scan;
            mutator->hole_start = (u8 *) immix_line_address(heap, scan, first_line);
            mutator->cursor = mutator->hole_start;
            mutator->limit = (u8 *) immix_line_address(heap, scan, last_line + 1);
            return 1;
        }
        scan = next;
    }

    /* 2. Free block (whole-block hole), recommitting if it was trimmed. */
    scan = heap->free_blocks.head;
    while (scan && ((!gc_thread && scan->chunk->emergency) || scan->pending_obj_sweep)) {
        scan = scan->next;
    }
    if (!scan) return 0;
    immix_block_list_unlink(&heap->free_blocks, scan);
    if (scan->decommitted) {
        if (heap->platform.commit(heap->platform.context, scan->start,
                                  heap->config.block_size) != IMMIX_OK) {
            immix_block_list_push(&heap->free_blocks, scan);
            return 0;
        }
        scan->decommitted = 0;
        /* Do NOT reset ever_used here.  Fresh chunk blocks enter this same
         * branch with ever_used == 0 (mmap guarantees zero pages, so the bump
         * path may skip the memset), but a block decommitted by trim may come
         * back with stale contents: Windows zero-fills MEM_COMMIT pages and
         * Linux MADV_DONTNEED discards them, but Darwin pages are only
         * lazily reclaimed and reuse yields unspecified bytes.  Keeping
         * ever_used == 1 makes immix_block_bump memset every object on
         * recommitted blocks. */
        heap->stats.committed_bytes += heap->config.block_size;
        scan->chunk->committed_size += heap->config.block_size;
    }
    memset(scan->line_state, 0, heap->line_bitmap_bytes);
    memset(scan->object_starts, 0, heap->start_bitmap_bytes);
    scan->state = IMMIX_BLOCK_ACTIVE;
    mutator->block = scan;
    mutator->hole_start = scan->start;
    mutator->cursor = scan->start;
    mutator->limit = scan->start + heap->config.block_size;
    return 1;
}

/* Caller holds heap->lock. Keep the GC's own emergency reserve intact. */
static s32 immix_grow_soft_limit_locked(ImmixHeap *heap, size_t needed) {
    u64 limit = heap->config.heap_limit;
    u64 ceiling = immix_budget_locked(heap);
    u64 required, next, increment;
    if (!limit || limit >= ceiling) return 0;
    if ((u64) needed > UINT64_MAX - heap->managed_capacity_bytes) return 0;
    required = heap->managed_capacity_bytes + (u64) needed;
    if (required <= limit || required > ceiling) return 0;
    increment = heap->config.growth_chunk_size;
    if (increment < heap->config.block_size) increment = heap->config.block_size;
    next = increment > ceiling - limit ? ceiling : limit + increment;
    if (next < required) next = required;
    immix_publish_limit_locked(heap, next);
    return 1;
}

static void *immix_block_allocate_large(ImmixMutator *mutator,
                                        size_t aligned_size,
                                        ImmixObjectKind kind) {
    ImmixHeap *heap = mutator->heap;
    ImmixLargeObject *los;
    void *address;
    uintptr_t aligned;
    size_t reserve_total;
    s32 grew;

    if (aligned_size > SIZE_MAX - (heap->config.object_alignment - 1u)) {
        immix_stats_record_allocation_failure(heap);
        return NULL;
    }
    reserve_total = aligned_size + heap->config.object_alignment - 1u;

    /* Claim hard-limit capacity before doing an OS reservation. */
    spin_lock(&heap->lock);

    immix_release_empty_chunks_for(heap, aligned_size);
    grew = immix_grow_soft_limit_locked(heap, aligned_size);
    u64 budget = immix_budget_locked(heap);
    if (budget > heap->config.heap_limit) budget = heap->config.heap_limit;
    if (heap->config.heap_limit && (heap->managed_capacity_bytes > budget ||
        aligned_size > budget - heap->managed_capacity_bytes)) {
        spin_unlock(&heap->lock);
        if (grew) gc_request_explicit(heap->jvm);
        immix_stats_record_allocation_failure(heap);
        return NULL;
    }
    heap->managed_capacity_bytes += (u64) aligned_size;
    spin_unlock(&heap->lock);
    if (grew) gc_request_explicit(heap->jvm);

    los = (ImmixLargeObject *) jvm_calloc((u32) sizeof(ImmixLargeObject));
    if (!los) {
        spin_lock(&heap->lock);
        heap->managed_capacity_bytes -= (u64) aligned_size;
        spin_unlock(&heap->lock);
        return NULL;
    }

    address = heap->platform.reserve(heap->platform.context, reserve_total,
                                     heap->config.object_alignment);
    if (!address) {
        jvm_free(los);
        spin_lock(&heap->lock);
        heap->managed_capacity_bytes -= (u64) aligned_size;
        spin_unlock(&heap->lock);
        immix_stats_record_allocation_failure(heap);
        return NULL;
    }
    aligned = immix_align_up((uintptr_t) address, heap->config.object_alignment);
    if (heap->platform.commit(heap->platform.context, (void *) aligned,
                              aligned_size) != IMMIX_OK) {
        heap->platform.release(heap->platform.context, address, reserve_total);
        jvm_free(los);
        spin_lock(&heap->lock);
        heap->managed_capacity_bytes -= (u64) aligned_size;
        spin_unlock(&heap->lock);
        immix_stats_record_allocation_failure(heap);
        return NULL;
    }
    los->address = (void *) aligned;
    los->reservation = address;
    los->size = aligned_size;
    los->reserved_size = reserve_total;
    los->marked_epoch = 0;
    los->kind = (u8) kind;
    if (heap->config.zero_on_allocate) {
        memset(los->address, 0, aligned_size);
    }

    spin_lock(&heap->lock);
    los->next = heap->large_objects;
    heap->large_objects = los;
    immix_los_hash_insert(heap, los);
    heap->stats.requested_bytes += (u64) aligned_size;
    heap->stats.live_bytes += (u64) aligned_size;
    s32 wake = immix_add_debt_locked(heap, aligned_size);
    heap->stats.allocation_count++;
    heap->stats.live_object_count++;
    heap->stats.large_object_bytes += (u64) aligned_size;
    heap->stats.large_object_count++;
    heap->stats.committed_bytes += (u64) aligned_size;
    heap->stats.reserved_bytes += (u64) reserve_total;
    mutator->allocated_bytes += (u64) aligned_size;
    spin_unlock(&heap->lock);
    if (wake) immix_wake_collector(heap);
    return los->address;
}

static void *immix_block_bump(ImmixMutator *mutator, ImmixBlock *block,
                              size_t aligned_size) {
    ImmixHeap *heap = mutator->heap;
    u8 *cursor = mutator->cursor;

    mutator->cursor = cursor + aligned_size;
    immix_start_bit_set(heap, block, cursor);
    if (heap->config.zero_on_allocate && block->ever_used) {
        memset(cursor, 0, aligned_size);
    }
    block->ever_used = 1;
    immix_record_fast_allocation(mutator, aligned_size);
    return cursor;
}

static ImmixResult immix_block_request_collection(ImmixMutator *mutator, ImmixAllocMode mode,
                                                  size_t requested_bytes) {
    ImmixHeap *heap = mutator->heap;
    ImmixCollectionReason reason;
    u64 live_bytes;
    u64 managed_capacity_bytes;
    u64 heap_limit;

    /* A failing GC history/finalizer allocation must not schedule itself
     * indefinitely when the emergency reserve is exhausted. */
    if (!heap->vm_ops.request_collection ||
        (mutator->thread_info && mutator->thread_info->type == THREAD_TYPE_GC))
        return IMMIX_ERR_OUT_OF_MEMORY;
    spin_lock(&heap->lock);
    live_bytes = heap->stats.live_bytes;
    managed_capacity_bytes = heap->managed_capacity_bytes;
    heap_limit = (u64) heap->config.heap_limit;
    spin_unlock(&heap->lock);
    if (heap_limit != 0 &&
        (live_bytes >= heap_limit || managed_capacity_bytes >= heap_limit ||
         (u64) requested_bytes >= heap_limit - live_bytes ||
         (u64) requested_bytes >= heap_limit - managed_capacity_bytes)) {
        reason = IMMIX_GC_HEAP_LIMIT;
    } else {
        reason = IMMIX_GC_ALLOCATION_DEBT;
    }
    return heap->vm_ops.request_collection(heap->vm_ops.context,
                                           mode == IMMIX_SLOW_SAFEPOINT ? mutator->thread_info : NULL, reason,
                                           requested_bytes);
}

static void *immix_block_allocate(ImmixMutator *mutator,
                                  size_t size,
                                  ImmixObjectKind kind,
                                  ImmixAllocMode mode) {
    ImmixHeap *heap = mutator->heap;
    size_t aligned_size;
    s32 gc_retried = 0;

    aligned_size = immix_align_up(size, heap->config.object_alignment);
    if (aligned_size == 0) return NULL;

    if (kind == IMMIX_OBJECT_LARGE ||
        (aligned_size >= heap->config.large_object_threshold &&
         (!(mutator->thread_info &&
            mutator->thread_info->type == THREAD_TYPE_GC) ||
          aligned_size >= heap->config.block_size))) {
        void *large = immix_block_allocate_large(mutator, aligned_size, kind);
        if (!large && mode != IMMIX_FAST &&
            immix_block_request_collection(mutator, mode, aligned_size) == IMMIX_OK) {
            large = immix_block_allocate_large(mutator, aligned_size, kind);
        }
        return large;
    }

    /* Fast path: bump inside the current hole. */
    if (mutator->cursor &&
        aligned_size <= (size_t) (mutator->limit - mutator->cursor)) {
        return immix_block_bump(mutator, mutator->block, aligned_size);
    }
    /* No heap lock, root publishing or debt flush to change gaps in a
     * privately owned block. The normal bump still zeros and accounts. */
    if (mutator->block && mutator->block->exact &&
        immix_gap_take(mutator, mutator->block, (u32) aligned_size)) {
        return immix_block_bump(mutator, mutator->block, aligned_size);
    }
    if (mode == IMMIX_FAST) return NULL;

    immix_publish_mutator_stats(heap, mutator);

    for (;;) {
        u32 first_line = 0, last_line = 0;
        s32 grew;

        spin_lock(&heap->lock);

        /* Continue in another hole of the current block. The old hole's
         * allocated prefix must become LIVE or a later re-acquisition of this
         * block would hand the same lines out again. */
        if (mutator->block) {
            u32 from_line = immix_line_of(heap, mutator->block->start, mutator->limit);
            if (!mutator->block->exact && immix_find_hole(heap, mutator->block, from_line, aligned_size,
                                &first_line, &last_line)) {
                immix_block_publish_prefix(heap, mutator);
                mutator->hole_start = (u8 *) immix_line_address(heap, mutator->block,
                                                                first_line);
                mutator->cursor = mutator->hole_start;
                mutator->limit = (u8 *) immix_line_address(heap, mutator->block,
                                                           last_line + 1);
                spin_unlock(&heap->lock);
                return immix_block_bump(mutator, mutator->block, aligned_size);
            }
            immix_block_release_current(heap, mutator);
        }

        /* Acquire a recyclable or free block. */
        if (immix_block_try_acquire(heap, mutator, aligned_size)) {
            spin_unlock(&heap->lock);
            return immix_block_bump(mutator, mutator->block, aligned_size);
        }

        /* Raise the soft limit before creating a block, within the VM budget. */
        grew = immix_grow_soft_limit_locked(heap, heap->config.block_size);
        /* Grow by one bounded chunk. */
        if (immix_chunk_create(heap, heap->config.growth_chunk_size, 0) == IMMIX_OK &&
            immix_block_try_acquire(heap, mutator, aligned_size)) {
            spin_unlock(&heap->lock);
            if (grew) gc_request_explicit(heap->jvm);
            return immix_block_bump(mutator, mutator->block, aligned_size);
        }

        spin_unlock(&heap->lock);
        if (grew) gc_request_explicit(heap->jvm);

        /* Ask the VM for a collection, then retry exactly once. */
        if (!gc_retried) {
            size_t needed = heap->config.block_size;
            if (immix_block_request_collection(mutator, mode, needed) == IMMIX_OK) {
                gc_retried = 1;
                continue;
            }
        }
        spin_lock(&heap->lock);
        u64 live = heap->stats.live_bytes, committed = heap->stats.committed_bytes;
        u64 capacity = heap->managed_capacity_bytes, limit = heap->config.heap_limit;
        u64 budget = immix_budget_locked(heap);
        spin_unlock(&heap->lock);
        jvm_printf("[IMMIX] alloc failed size=%llu live=%llu committed=%llu limit=%llu capacity=%llu budget=%llu retried=%d\n",
                   (unsigned long long) aligned_size, (unsigned long long) live,
                   (unsigned long long) committed, (unsigned long long) limit,
                   (unsigned long long) capacity, (unsigned long long) budget, gc_retried);
        immix_stats_record_allocation_failure(heap);
        return NULL;
    }
}

static ImmixResult immix_block_mutator_initialize(ImmixMutator *mutator) {
    /* No block is acquired until the first allocation needs one. */
    mutator->block = NULL;
    mutator->cursor = NULL;
    mutator->limit = NULL;
    mutator->hole_start = NULL;
    return IMMIX_OK;
}

/*
 * STW flush: publish the cursor so the sweep can protect the owner's unused
 * hole tail from being handed to another mutator. The owner keeps the block.
 */
static void immix_block_mutator_flush(ImmixMutator *mutator) {
    if (mutator->block) {
        mutator->block->pub_cursor = mutator->cursor;
        mutator->block->pub_limit = mutator->limit;
    }
}

/* Detach-time release: the whole block, including the unused tail, is returned. */
static void immix_block_mutator_release(ImmixMutator *mutator) {
    if (!mutator->block) return;
    spin_lock(&mutator->heap->lock);
    immix_block_release_current(mutator->heap, mutator);
    spin_unlock(&mutator->heap->lock);
}

static ImmixResult immix_block_object_size(const ImmixHeap *heap,
                                           const ImmixBlock *block,
                                           const u8 *address,
                                           size_t raw_size,
                                           size_t *out_aligned_size) {
    size_t offset;
    size_t aligned_size;

    if (!block || !address || !out_aligned_size ||
        address < block->start ||
        address >= block->start + heap->config.block_size ||
        ((uintptr_t) address & (heap->config.object_alignment - 1u)) != 0 ||
        raw_size < sizeof(MemoryBlock)) {
        return IMMIX_ERR_INVALID_STATE;
    }
    offset = (size_t) (address - block->start);
    aligned_size = immix_align_up(raw_size, heap->config.object_alignment);
    if (aligned_size == 0 || aligned_size > heap->config.block_size - offset) {
        return IMMIX_ERR_INVALID_STATE;
    }
    *out_aligned_size = aligned_size;
    return IMMIX_OK;
}

/* The bitmap iterator already identifies an aligned address inside this
 * block. Keep the size validation, but avoid repeating generic pointer and
 * alignment checks for every object visited during a sweep. */
static inline size_t immix_block_aligned_size_at_start_bit(
        const ImmixHeap *heap, u32 bit, s32 raw_size) {
    size_t offset;
    size_t aligned_size;
    size_t alignment = heap->config.object_alignment;

    if (raw_size < (s32) sizeof(MemoryBlock) ||
        bit >= (heap->config.block_size >> heap->object_alignment_shift)) {
        return 0;
    }
    offset = (size_t) bit << heap->object_alignment_shift;
    aligned_size = ((size_t) raw_size + alignment - 1u) & ~(alignment - 1u);
    if (aligned_size > heap->config.block_size - offset) {
        return 0;
    }
    return aligned_size;
}

static ImmixResult immix_block_mark_range(ImmixHeap *heap,
                                          ImmixBlock *block,
                                          const u8 *address,
                                          size_t aligned_size, int parallel) {
    u32 first_line;
    u32 last_line;

    /* Both callers validate and align the object range before calling us. */
    first_line = immix_line_of(heap, block->start, address);
    last_line = immix_line_of(heap, block->start,
                              address + aligned_size - 1u);
    if (last_line >= heap->lines_per_block) return IMMIX_ERR_INVALID_STATE;
    immix_set_lines(block->line_marks, first_line, last_line, parallel);
    return IMMIX_OK;
}

static ImmixResult immix_block_mark_object(ImmixHeap *heap,
                                           MemoryBlock *object,
                                           size_t object_size, ImmixChunk **hint) {
    ImmixBlock *block;
    ImmixLargeObject *los;
    size_t aligned_size;

    /* Most objects are in blocks; avoid an LOS lookup on every mark. */
    block = hint ? immix_lookup_block(heap, object, hint) : immix_block_of_address(heap, object);
    if (!block) {
        los = immix_los_record_of(heap, object);
        if (los) {
            los->marked_epoch = heap->mark_epoch;
        }
        return IMMIX_OK; /* not an Immix object (e.g. a JClass) */
    }

    if (heap->config.enable_validation &&
        !immix_start_bit_test(heap, block, (const u8 *) object)) {
        return IMMIX_ERR_INVALID_STATE;
    }
    if (immix_block_object_size(heap, block, (const u8 *) object,
                                object_size, &aligned_size) != IMMIX_OK) {
        return IMMIX_ERR_INVALID_STATE;
    }
    return immix_block_mark_range(heap, block, (const u8 *) object,
                                  aligned_size, hint != NULL);
}

/* Clears dead-object start bits and destroys monitors in one block.
 * Shared by the STW fast path (active blocks) and the lazy completion.
 * Does NOT touch pending_obj_sweep: the caller clears the flag under
 * heap->lock together with the block's list re-classification, so the
 * chunk-release/trim guards stay effective for the whole sweep window.
 * Reclaimed accounting is returned, not applied: callers fold it into
 * heap->stats under the lock they already hold.
 * validate_live_only: the lazy drain runs after the STW phase already
 * freed dead JClasses, and immix_object_header_valid dereferences
 * mb->clazz - for a dead object that pointer may dangle. Live objects
 * always outlive their class, so the drain validates survivors only. */
static ImmixResult immix_block_sweep_objects(ImmixHeap *heap, ImmixBlock *b,
                                             const ImmixSweepOps *ops,
                                             s32 validate_live_only,
                                             u32 *out_live_bytes,
                                             u32 *out_live_objects,
                                             u64 *out_reclaimed_bytes,
                                             u32 *out_reclaimed_objects) {
    u32 block_live_bytes = 0;
    u32 block_live_objects = 0;
    u64 block_reclaimed_bytes = 0;
    u32 block_reclaimed_objects = 0;
    /* Only a quarantined, non-emergency block may publish an exact index.
     * ACTIVE blocks retain their owner's reserved cursor through the STW. */
    s32 exact = heap->config.exact_holes && b->pending_obj_sweep && !b->chunk->emergency;
    u32 last_end = 0;
    if (exact) immix_gap_index(b)->mask = 0;
    u32 bit;
    ImmixStartBitIterator iterator = {0};
    while (immix_start_bit_iterator_next(heap, b, &iterator, &bit)) {
        u8 *addr = b->start + ((size_t) bit << heap->object_alignment_shift);
        MemoryBlock *mb = (MemoryBlock *) addr;
        size_t size;
        s32 live;
        if ((size_t) (addr - b->start) + sizeof(MemoryBlock) > heap->config.block_size)
            return IMMIX_ERR_INVALID_STATE;
        size = immix_block_aligned_size_at_start_bit(heap, bit, mb->heap_size);
        if (!size) {
            return IMMIX_ERR_INVALID_STATE;
        }
        live = ops->is_live(ops->context, mb);
        if (heap->config.enable_validation &&
            (!validate_live_only || live) &&
            !immix_object_header_valid(mb, 0)) {
            return IMMIX_ERR_INVALID_STATE;
        }
        if (exact && addr < b->start + last_end) return IMMIX_ERR_INVALID_STATE;
        if (live) {
            if (exact) {
                /* Every dead start below addr has already been destroyed and
                 * cleared. Include both partial lines in the same gap. */
                u32 offset = (u32) (addr - b->start);
                immix_gap_add(b, last_end, offset - last_end, (last_end + 63u) & ~63u);
                last_end = offset + (u32) size;
            }
            if (immix_block_mark_range(heap, b, addr, size, 0) != IMMIX_OK) {
                return IMMIX_ERR_INVALID_STATE;
            }
            block_live_bytes += (u32) size;
            block_live_objects++;
        } else {
            if (ops->before_reclaim) {
                ops->before_reclaim(ops->context, mb);
            }
            immix_start_bit_clear(heap, b, addr);
            block_reclaimed_bytes += (u64) size;
            block_reclaimed_objects++;
        }
    }
    if (exact && block_live_objects) {
        immix_gap_add(b, last_end, heap->config.block_size - last_end, (last_end + 63u) & ~63u);
        b->exact = 1;
        if (heap->config.exact_holes == 2 && !immix_gap_verify(heap, b)) {
            jvm_printf("[IMMIX] invalid gap index after sweep at %p\n", b->start);
            abort();
        }
    }
    if (out_live_bytes) *out_live_bytes = block_live_bytes;
    if (out_live_objects) *out_live_objects = block_live_objects;
    if (out_reclaimed_bytes) *out_reclaimed_bytes = block_reclaimed_bytes;
    if (out_reclaimed_objects) *out_reclaimed_objects = block_reclaimed_objects;
    return IMMIX_OK;
}

/* Puts a fully swept, unowned block into its availability list. Callers
 * must hold heap->lock. */
static void immix_block_classify_into_lists(ImmixHeap *heap, ImmixBlock *b) {
    immix_block_update_best_hole(heap, b);
    if (b->free_line_count == 0) {
        b->state = IMMIX_BLOCK_FULL;
        immix_block_list_push(&heap->full_blocks, b);
    } else if (b->free_line_count == heap->lines_per_block) {
        b->state = IMMIX_BLOCK_FREE;
        immix_block_list_push(&heap->free_blocks, b);
    } else {
        b->state = IMMIX_BLOCK_RECYCLABLE;
        immix_block_list_push(&heap->recyclable_blocks, b);
    }
}

void immix_pin_block(ImmixHeap *heap, const void *object) {
    ImmixBlock *block = immix_block_of_address(heap, object);
    if (block) block->pinned = 1;
}

/* All starts are live after the synchronous drain. Never move an object
 * with a monitor, a legacy address, or a registration in a VM side list. */
static s32 immix_can_evacuate(ImmixHeap *heap, ImmixBlock *block, ImmixMoveStats *stats) {
    ImmixStartBitIterator it = {0};
    u32 bit;
    if (block->pinned) {
        stats->pinned_roots++;
        return 0;
    }
    while (immix_start_bit_iterator_next(heap, block, &it, &bit)) {
        MemoryBlock *mb = (MemoryBlock *) (block->start + ((size_t) bit << heap->object_alignment_shift));
        if ((mb->gcflag & GCFLAG_WORD_MASK) != GCWORD_HASH) {
            stats->pinned_monitors++;
            return 0;
        }
        if (mb->gcflag & GCFLAG_ADDRESS_EXPOSED) {
            stats->pinned_addresses++;
            return 0;
        }
        if (GCFLAG_WEAKREFERENCE_GET(mb->gcflag) || GCFLAG_JLOADER_GET(mb->gcflag) ||
            GCFLAG_JTHREAD_GET(mb->gcflag) ||
            (mb->type == MEM_TYPE_INS && mb->clazz->finalizeMethod)) return 0;
    }
    return 1;
}

static void immix_reset_source(ImmixHeap *heap, ImmixBlock *src) {
    memset(src->object_starts, 0, heap->start_bitmap_bytes);
    memset(src->line_marks, 0, heap->line_bitmap_bytes);
    memset(src->line_state, 0, heap->line_bitmap_bytes);
    src->free_line_count = heap->lines_per_block;
    src->live_bytes = src->live_object_count = 0;
}

/* Copy one entire source into an already reserved contiguous tail. The
 * old header is a temporary forwarding record, never a second live object.
 * Source storage stays quarantined until the VM finishes fixing slots. */
static void immix_copy_block(ImmixHeap *heap, ImmixBlock *src, ImmixBlock *dst,
                             u8 *copy, ImmixMoveStats *stats) {
    ImmixStartBitIterator it = {0};
    u32 bit;
    while (immix_start_bit_iterator_next(heap, src, &it, &bit)) {
        MemoryBlock *old = (MemoryBlock *) (src->start + ((size_t) bit << heap->object_alignment_shift));
        size_t size = immix_block_aligned_size_at_start_bit(heap, bit, old->heap_size);
        memcpy(copy, old, size);
        if (old->mark_word) stats->hashes++;
        immix_start_bit_set(heap, dst, copy);
        dst->live_bytes += (u32) size;
        dst->live_object_count++;
        old->mark_word = (uintptr_t) copy;
        old->gcflag |= GCWORD_FORWARDED;
        copy += size;
    }
    stats->bytes += src->live_bytes;
    stats->objects += src->live_object_count;
    immix_reset_source(heap, src);
}

static void immix_publish_target(ImmixHeap *heap, ImmixBlock *dst, u8 *start, size_t used) {
    dst->ever_used = 1;
    if (immix_block_mark_range(heap, dst, start, used, 0) != IMMIX_OK) abort();
    memcpy(dst->line_state, dst->line_marks, heap->line_bitmap_bytes);
    dst->free_line_count = immix_count_free_lines(heap, dst);
    immix_block_classify_into_lists(heap, dst);
}

/* A slide group is a destination followed by its incoming sources. Their
 * original starts and fields must survive the entire slot rewrite. Record
 * final addresses directly, even if they overlap another original header.
 * Only the identity hash needs saving outside the heap. */
static void immix_forward_slides(ImmixHeap *heap, ImmixBlockList *plan, u32 *hashes,
                                 ImmixMoveStats *stats) {
    u8 *next = NULL, *end = NULL;
    for (ImmixBlock *b = plan->head; b; b = b->next) {
        s32 local = b->state == IMMIX_BLOCK_SLIDE_TARGET;
        if (local) {
            next = b->start;
            end = next + heap->config.block_size;
            stats->compacted++;
        }
        ImmixStartBitIterator it = {0};
        u32 bit;
        while (immix_start_bit_iterator_next(heap, b, &it, &bit)) {
            u8 *addr = b->start + ((size_t) bit << heap->object_alignment_shift);
            MemoryBlock *old = (MemoryBlock *) addr;
            size_t size = immix_block_aligned_size_at_start_bit(heap, bit, old->heap_size);
            if (!size || size > (size_t) (end - next) || (local && next > addr)) abort();
            if (next != addr) {
                *hashes++ = (u32) old->mark_word;
                if (old->mark_word) stats->hashes++;
                old->mark_word = (uintptr_t) next;
                old->gcflag |= GCWORD_FORWARDED;
                stats->objects++;
                stats->bytes += size;
                if (local) {
                    stats->slid_objects++;
                    stats->slid_bytes += size;
                }
            }
            next += size;
        }
    }
}

/* Iterate in the exact forwarding order. Sliding left cannot overwrite an
 * unread object or insert a start ahead of the bitmap iterator. Incoming
 * objects are appended only after the original target is fully packed. */
static void immix_finish_slides(ImmixHeap *heap, ImmixBlockList *plan, const u32 *hashes,
                                ImmixBlockList *sources, s32 verify) {
    ImmixBlock *dst;
    while ((dst = immix_block_list_pop(plan)) != NULL) {
        ImmixBlock *b = dst;
        for (;;) {
            ImmixStartBitIterator it = {0};
            u32 bit;
            while (immix_start_bit_iterator_next(heap, b, &it, &bit)) {
                u8 *addr = b->start + ((size_t) bit << heap->object_alignment_shift);
                MemoryBlock *old = (MemoryBlock *) addr;
                if ((old->gcflag & GCFLAG_WORD_MASK) != GCWORD_FORWARDED) continue;
                u8 *to = (u8 *) old->mark_word;
                size_t size = immix_block_aligned_size_at_start_bit(heap, bit, old->heap_size);
                if (b == dst) immix_start_bit_clear(heap, b, addr);
                old->mark_word = *hashes++;
                old->gcflag &= ~GCFLAG_WORD_MASK;
                memmove(to, addr, size);
                immix_start_bit_set(heap, dst, to);
            }
            if (b != dst) {
                dst->live_bytes += b->live_bytes;
                dst->live_object_count += b->live_object_count;
                immix_reset_source(heap, b);
                immix_block_list_push(sources, b);
            }
            if (!plan->head || plan->head->state != IMMIX_BLOCK_EVAC_SOURCE) break;
            b = immix_block_list_pop(plan);
        }
        if (verify) memset(dst->start + dst->live_bytes, 0xdd, heap->config.block_size - dst->live_bytes);
        memset(dst->line_marks, 0, heap->line_bitmap_bytes);
        immix_publish_target(heap, dst, dst->start, dst->live_bytes);
    }
}

/* Plan whole-block groups before touching any headers. A target is never
 * also a source. Each empty target accepts at least two half-block sources. */
void immix_evacuate(ImmixHeap *heap, ImmixMoveStats *stats,
                    void (*fix_references)(void *context, s32 verify), void *context, s32 verify) {
    ImmixBlockList buckets[4] = {0}, sources = {0}, skipped = {0};
    ImmixBlockList copies = {0}, slides = {0};
    ImmixBlock *b;
    u32 remaining = 0, bucket = 0, slide_objects = 0;
    u64 planned = 0;
    if (!heap->collecting || heap->config.exact_holes || heap->config.backend != IMMIX_BACKEND_BLOCK ||
        heap->pending_sweep_blocks.count || !fix_references) return;
    spin_lock(&heap->lock);
    ImmixBlockList scan = heap->recyclable_blocks;
    memset(&heap->recyclable_blocks, 0, sizeof(ImmixBlockList));
    while ((b = immix_block_list_pop(&scan)) != NULL) {
        u32 used = heap->lines_per_block - b->free_line_count;
        if (!b->chunk->emergency && used && used <= heap->lines_per_block / 2 &&
            b->live_bytes <= heap->config.block_size / 2) {
            stats->candidates++;
            if (immix_can_evacuate(heap, b, stats)) {
                immix_block_list_push(&buckets[(used * 8 - 1) / heap->lines_per_block], b);
                remaining++;
                continue;
            }
            stats->pinned++;
        }
        immix_block_list_push(&heap->recyclable_blocks, b);
    }

    while (remaining >= 2 && planned + heap->config.block_size <= 16u * 1024u * 1024u) {
        ImmixBlock *dst;
        while ((dst = immix_block_list_pop(&heap->free_blocks)) != NULL) {
            if (!dst->decommitted && !dst->chunk->emergency) break;
            immix_block_list_push(&skipped, dst);
        }
        /* A fragmented heap may have no empty committed blocks at all.
         * In that case retire one candidate as a destination and fill its
         * largest free run. No source can ever also become a destination. */
        if (!dst) {
            while (!buckets[bucket].head) bucket++;
            dst = immix_block_list_pop(&buckets[bucket]);
            remaining--;
        }
        while (!buckets[bucket].head) bucket++;
        size_t capacity = (size_t) dst->best_hole_lines << heap->line_size_shift;
        ImmixBlockList *plan = &copies;
        if (buckets[bucket].head->live_bytes > capacity) {
            /* Only compact if the first whole source cannot use the best
             * hole. Both the target and the source passed all pin checks. */
            dst->state = IMMIX_BLOCK_SLIDE_TARGET;
            plan = &slides;
            capacity = heap->config.block_size - dst->live_bytes;
            planned += dst->live_bytes;
            slide_objects += dst->live_object_count;
        }
        immix_block_list_push(plan, dst);
        while (remaining) {
            while (!buckets[bucket].head) bucket++;
            b = buckets[bucket].head;
            if (b->live_bytes > capacity) break;
            immix_block_list_pop(&buckets[bucket]);
            capacity -= b->live_bytes;
            planned += b->live_bytes;
            if (plan == &slides) slide_objects += b->live_object_count;
            b->state = IMMIX_BLOCK_EVAC_SOURCE;
            immix_block_list_push(plan, b);
            remaining--;
        }
    }
    for (; bucket < 4; bucket++) {
        while ((b = immix_block_list_pop(&buckets[bucket])) != NULL)
            immix_block_list_push(&heap->recyclable_blocks, b);
    }
    while ((b = immix_block_list_pop(&skipped)) != NULL)
        immix_block_list_push(&heap->free_blocks, b);

    /* Bounded by the 16 MiB plan. A failed reservation cancels only
     * slide groups. Ordinary copies remain allocation-free. */
    u32 *hashes = slide_objects ? jvm_malloc(slide_objects * sizeof(u32)) : NULL;
    if (!hashes) {
        while ((b = immix_block_list_pop(&slides)) != NULL) {
            if (b->state == IMMIX_BLOCK_SLIDE_TARGET) stats->compact_skipped++;
            b->state = IMMIX_BLOCK_RECYCLABLE;
            immix_block_list_push(&heap->recyclable_blocks, b);
        }
    }
    ImmixBlock *dst;
    while ((dst = immix_block_list_pop(&copies)) != NULL) {
        u8 *start = dst->start + ((size_t) dst->best_hole_line << heap->line_size_shift);
        size_t used = 0;
        while (copies.head && copies.head->state == IMMIX_BLOCK_EVAC_SOURCE) {
            b = immix_block_list_pop(&copies);
            u32 bytes = b->live_bytes;
            immix_copy_block(heap, b, dst, start + used, stats);
            used += bytes;
            immix_block_list_push(&sources, b);
        }
        if (dst->state == IMMIX_BLOCK_FREE) stats->targets++;
        else stats->holes++;
        immix_publish_target(heap, dst, start, used);
    }
    if (hashes) immix_forward_slides(heap, &slides, hashes, stats);
    if (sources.count || slides.count) fix_references(context, 0);
    if (hashes) {
        immix_finish_slides(heap, &slides, hashes, &sources, verify);
        jvm_free(hashes);
    }
    if (sources.count && verify) fix_references(context, 1);
    stats->sources = sources.count;
    /* A destination in an existing hole or a compacted block consumes no
     * whole free block. Exclude reclaimed garbage and later OS decommit. */
    stats->net_free_block_bytes = (u64) (stats->sources - stats->targets) * heap->config.block_size;
    while ((b = immix_block_list_pop(&sources)) != NULL) {
        if (verify) memset(b->start, 0xdd, heap->config.block_size);
        immix_block_classify_into_lists(heap, b);
    }
    /* Moving changes neither live/reclaimed counts nor allocation debt. */
    spin_unlock(&heap->lock);
}

/* Lazy completion: clear dead starts in deferred blocks and classify them
 * into their availability lists. Called post-resume (GC thread, world
 * running) and at the next collection begin (safety net, world stopped).
 * Each block is popped and re-classified under heap->lock but swept outside
 * it so mutator slow paths stay live; no mutator can reach a quarantined
 * block's start bitmap or line marks. On a sweep failure the block is
 * pushed back onto the pending list (still quarantined) so its capacity is
 * never silently dropped from the allocator. */
ImmixResult immix_sweep_pending_objects(ImmixHeap *heap, const ImmixSweepOps *ops) {
    if (!immix_heap_is_valid(heap) || !ops || !ops->is_live) {
        return IMMIX_ERR_INVALID_ARGUMENT;
    }
    for (;;) {
        ImmixBlock *b;
        u32 live_bytes = 0, live_objects = 0;
        u64 reclaimed_bytes = 0;
        u32 reclaimed_objects = 0;
        ImmixResult rc;

        spin_lock(&heap->lock);
        b = immix_block_list_pop(&heap->pending_sweep_blocks);
        spin_unlock(&heap->lock);
        if (!b) break;

        rc = immix_block_sweep_objects(heap, b, ops, 1, &live_bytes,
                                       &live_objects, &reclaimed_bytes,
                                       &reclaimed_objects);
        if (rc != IMMIX_OK) {
            spin_lock(&heap->lock);
            immix_block_list_push(&heap->pending_sweep_blocks, b);
            spin_unlock(&heap->lock);
            return rc;
        }

        spin_lock(&heap->lock);
        /* The object sweep above may have ADDED line marks (objects that
         * were only garbage_mark-alive at STW, e.g. the classloader grace
         * keep-alive).  Re-derive the allocator view (line_state /
         * free_line_count) from the updated line marks before the block
         * re-enters the availability lists, or stale FREE lines would be
         * handed out over live objects. */
        if (!b->exact) {
            memcpy(b->line_state, b->line_marks, heap->line_bitmap_bytes);
            b->free_line_count = immix_count_free_lines(heap, b);
        }
        /* refine the line-mark estimate the STW phase recorded */
        heap->stats.live_bytes += (u64) live_bytes - (u64) b->live_bytes;
        heap->stats.requested_bytes += (u64) live_bytes - (u64) b->live_bytes;
        heap->stats.live_object_count += live_objects;
        heap->stats.reclaimed_bytes += reclaimed_bytes;
        heap->stats.reclaimed_object_count += reclaimed_objects;
        b->live_bytes = live_bytes;
        b->live_object_count = live_objects;
        b->pending_obj_sweep = 0;
        if (b->exact) immix_gap_publish(heap, b);
        else immix_block_classify_into_lists(heap, b);
        spin_unlock(&heap->lock);
    }
    return IMMIX_OK;
}

static ImmixResult immix_block_sweep(ImmixHeap *heap, const ImmixSweepOps *ops) {
    ImmixChunk *chunk;
    ImmixLargeObject *los, *los_prev;
    u64 live_bytes = 0;
    u64 live_objects = 0;

    spin_lock(&heap->lock);

    /* Validate LOS before mutating block lists or reclaiming any object. */
    for (los = heap->large_objects; los; los = los->next) {
        if (!immix_large_object_valid(los)) {
            spin_unlock(&heap->lock);
            return IMMIX_ERR_INVALID_STATE;
        }
    }

    /* Commit to rebuilding the indexes only here, not at collection_begin:
     * aborting before sweep must leave the previous lists usable. */
    for (ImmixMutator *m = heap->mutators; m; m = m->next) {
        if (m->block && m->block->exact) {
            immix_gap_finish(m, 0);
            m->hole_start = m->cursor;
        }
    }

    /* Blocks: recompute line states, reclaim dead objects, classify. */
    memset(&heap->free_blocks, 0, sizeof(ImmixBlockList));
    memset(&heap->recyclable_blocks, 0, sizeof(ImmixBlockList));
    memset(heap->gap_blocks, 0, sizeof(heap->gap_blocks));
    heap->gap_mask = 0;
    memset(&heap->full_blocks, 0, sizeof(ImmixBlockList));
    memset(&heap->pending_sweep_blocks, 0, sizeof(ImmixBlockList));

    for (chunk = heap->chunks; chunk; chunk = chunk->next) {
        u32 i;
        for (i = 0; i < chunk->block_count; i++) {
            ImmixBlock *b = &chunk->blocks[i];
            u32 block_live_bytes = 0;
            u32 block_live_objects = 0;

            /* Keep trimmed blocks acquirable after the block lists are rebuilt. */
            if (b->state == IMMIX_BLOCK_DECOMMITTED) {
                immix_block_list_push(&heap->free_blocks, b);
                continue;
            }

            if (b->state == IMMIX_BLOCK_ACTIVE) {
                /* the parked owner resumes bump-allocating into this block
                 * immediately after resume: dead starts must be cleared now */
                u64 block_reclaimed_bytes = 0;
                u32 block_reclaimed_objects = 0;
                ImmixResult rc = immix_block_sweep_objects(heap, b, ops, 0,
                                                           &block_live_bytes,
                                                           &block_live_objects,
                                                           &block_reclaimed_bytes,
                                                           &block_reclaimed_objects);
                if (rc != IMMIX_OK) {
                    spin_unlock(&heap->lock);
                    return rc;
                }
                heap->stats.reclaimed_bytes += block_reclaimed_bytes;
                heap->stats.reclaimed_object_count += block_reclaimed_objects;
            } else if (b->state != IMMIX_BLOCK_DECOMMITTED) {
                /* lazy sweep: defer the start-bit walk out of the STW. The
                 * block stays ONLY in pending_sweep_blocks (intrusive lists
                 * allow single membership) and is classified when drained;
                 * not allocatable until then. */
                u32 live_lines = immix_live_lines(heap, b->line_marks);
                block_live_bytes = live_lines * heap->config.line_size;
                block_live_objects = 0; /* precise count deferred */
                b->pending_obj_sweep = 1;
                immix_block_list_push(&heap->pending_sweep_blocks, b);
            }

            /* Keep the old index valid if an ACTIVE sweep failed and the
             * owner resumes. Only discard it when switching representations. */
            b->exact = 0;
            /* Only a provisional estimate for quarantined blocks. Their
             * precise index replaces line_state after the object walk. */
            if (b->pending_obj_sweep && heap->config.exact_holes && !chunk->emergency) {
                b->live_bytes = block_live_bytes;
                b->live_object_count = 0;
                live_bytes += block_live_bytes;
                continue;
            }
            memcpy(b->line_state, b->line_marks, heap->line_bitmap_bytes);

            /* The parked owner's unused hole tail stays reserved. */
            if (b->state == IMMIX_BLOCK_ACTIVE && b->pub_cursor && b->pub_limit &&
                b->pub_limit > b->pub_cursor) {
                u32 tail_first = immix_line_of(heap, b->start, b->pub_cursor);
                u32 tail_last = immix_line_of(heap, b->start, b->pub_limit - 1);
                immix_set_lines(b->line_state, tail_first, tail_last, 0);
            }

            b->live_bytes = block_live_bytes;
            b->live_object_count = block_live_objects;
            live_bytes += block_live_bytes;
            live_objects += block_live_objects;
            b->free_line_count = immix_count_free_lines(heap, b);

            if (b->state == IMMIX_BLOCK_ACTIVE) continue; /* owner keeps it */
            if (b->pending_obj_sweep) continue; /* drain classifies it */
            immix_block_classify_into_lists(heap, b);
        }
    }

    /* Large objects: release dead reservations, keep live ones. */
    los_prev = NULL;
    los = heap->large_objects;
    while (los) {
        ImmixLargeObject *next = los->next;
        if (los->marked_epoch == heap->mark_epoch) {
            live_bytes += los->size;
            live_objects++;
            los_prev = los;
        } else {
            if (ops->before_reclaim) {
                ops->before_reclaim(ops->context, (MemoryBlock *) los->address);
            }
            if (los_prev) los_prev->next = next;
            else heap->large_objects = next;
            immix_los_hash_remove(heap, los);
            heap->platform.release(heap->platform.context, los->reservation,
                                   los->reserved_size);
            heap->stats.committed_bytes -= (u64) los->size;
            heap->stats.reserved_bytes -= (u64) los->reserved_size;
            heap->stats.large_object_count--;
            heap->stats.large_object_bytes -= (u64) los->size;
            heap->stats.reclaimed_bytes += (u64) los->size;
            heap->stats.reclaimed_object_count++;
            heap->managed_capacity_bytes -= (u64) los->size;
            jvm_free(los);
        }
        los = next;
    }

    heap->stats.live_bytes = live_bytes;
    heap->stats.requested_bytes = live_bytes;
    heap->stats.live_object_count = live_objects;

    /* A surviving owner should only conservatively publish allocations made
     * after this collection, not the already-swept prefix from older cycles. */
    {
        ImmixMutator *mutator;
        for (mutator = heap->mutators; mutator; mutator = mutator->next) {
            if (mutator->block && mutator->cursor) {
                mutator->hole_start = mutator->cursor;
            }
        }
    }
    spin_unlock(&heap->lock);
    return IMMIX_OK;
}

static ImmixResult immix_block_visit_objects(ImmixHeap *heap,
                                             ImmixObjectVisitor visitor,
                                             void *context) {
    ImmixChunk *chunk;
    ImmixLargeObject *los;

    for (chunk = heap->chunks; chunk; chunk = chunk->next) {
        u32 i;
        for (i = 0; i < chunk->block_count; i++) {
            ImmixBlock *b = &chunk->blocks[i];
            u32 bit;
            ImmixStartBitIterator iterator = {0};
            if (b->state == IMMIX_BLOCK_DECOMMITTED) continue;
            while (immix_start_bit_iterator_next(heap, b, &iterator, &bit)) {
                u8 *addr = b->start + ((size_t) bit << heap->object_alignment_shift);
                MemoryBlock *mb = (MemoryBlock *) addr;
                ImmixObjectKind kind = mb->type == MEM_TYPE_ARR
                                       ? IMMIX_OBJECT_ARRAY
                                       : IMMIX_OBJECT_INSTANCE;
                size_t size = immix_block_aligned_size_at_start_bit(
                        heap, bit, mb->heap_size);
                if (!size ||
                    (heap->config.enable_validation && !immix_object_header_valid(mb,
                            b->state == IMMIX_BLOCK_SLIDE_TARGET || b->state == IMMIX_BLOCK_EVAC_SOURCE))) {
                    return IMMIX_ERR_INVALID_STATE;
                }
                if (visitor(context, mb, size, kind) != 0) {
                    return IMMIX_ERR_VISITOR_STOPPED;
                }
            }
        }
    }
    for (los = heap->large_objects; los; los = los->next) {
        if (!immix_large_object_valid(los)) {
            return IMMIX_ERR_INVALID_STATE;
        }
        if (visitor(context, (MemoryBlock *) los->address, los->size,
                    (ImmixObjectKind) los->kind) != 0) {
            return IMMIX_ERR_VISITOR_STOPPED;
        }
    }
    return IMMIX_OK;
}

static s32 immix_block_contains(const ImmixHeap *heap, const void *address) {
    return immix_block_of_address((ImmixHeap *) heap, address) != NULL;
}

static s32 immix_block_is_large_object(const ImmixHeap *heap, const void *object) {
    return immix_los_record_of((ImmixHeap *) heap, object) != NULL;
}

static ImmixResult immix_block_trim(ImmixHeap *heap, size_t target_committed_bytes) {
    ImmixResult result = IMMIX_OK;
    ImmixBlock *scan;

    if (!heap->config.enable_decommit) return IMMIX_ERR_UNSUPPORTED;

    spin_lock(&heap->lock);
    /*
     * Decommitted blocks stay in the free list; trim only flips their flag and
     * returns the pages. Acquisition recommits on demand.
     */
    for (scan = heap->free_blocks.head;
         scan && heap->stats.committed_bytes > target_committed_bytes;
         scan = scan->next) {
        if (scan->decommitted) continue;
        /* pending lazy-sweep blocks must keep their pages: the drain reads
         * object headers inside the block to classify dead starts */
        if (scan->pending_obj_sweep) continue;
        if (heap->platform.decommit(heap->platform.context, scan->start,
                                    heap->config.block_size) != IMMIX_OK) {
            result = IMMIX_ERR_OUT_OF_MEMORY;
            break;
        }
        scan->decommitted = 1;
        scan->state = IMMIX_BLOCK_DECOMMITTED;
        heap->stats.committed_bytes -= heap->config.block_size;
        scan->chunk->committed_size -= heap->config.block_size;
    }
    spin_unlock(&heap->lock);
    return result;
}
