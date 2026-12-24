#include <errno.h>
#include "jvm.h"
#include "garbage.h"
#include "jvm_util.h"
#include "jdwp.h"
#include "heapdump_hprof.h"

#define GC_PAUSE_CANCELLED_BEFORE_STOP (-2)

#if __JVM_PRI_ALLOC__


#endif

s32 _gc_thread_run(void *para);

void _dump_refer(GcCollector *collector);

void _gc_get_obj_name(GcCollector *collector, void *memblock, Utf8String *name);

void _garbage_clear(GcCollector *collector);

void _gc_copy_objs(MiniJVM *jvm);


s32 _gc_big_search(GcCollector *collector);

s32 _gc_pause_the_world(MiniJVM *jvm);

s32 _gc_resume_the_world(MiniJVM *jvm);

s32 _gc_wait_thread_suspend(MiniJVM *jvm, Runtime *runtime);

static void _gc_mark_object(GcCollector *collector, __refer ref);

s32 _gc_copy_objs_from_thread(Runtime *pruntime);

static s64 _garbage_collect(GcCollector *collector, ImmixCollectionReason trigger);

void _gc_print_obj_list(GcCollector *pType);

static s64 _gc_immix_collect(GcCollector *collector, s64 *out_mem_total, s64 *out_mem_free,
                             Utf8String **out_threads_dump, s64 *stw_start_ns,
                             s64 *out_stw_spent_ms, ImmixCollectionReason trigger);

static s32 _gc_immix_is_live(void *context, MemoryBlock *object);

static void _gc_splice_stage(GcCollector *collector);

static void _gc_immix_before_reclaim(void *context, MemoryBlock *object);

static ImmixResult _gc_request_collection(void *context,
                                          JavaThreadInfo *requesting_thread,
                                          ImmixCollectionReason reason,
                                          size_t requested_bytes);

static void _gc_signal_completed_cycle(GcCollector *collector);

static void _gc_request_collection_async(MiniJVM *jvm,
                                         ImmixCollectionReason reason,
                                         size_t requested_bytes);

#if __JVM_PRI_ALLOC__
static void _gc_malloc_adjust_soft_limit(GcCollector *collector, ImmixCollectionReason reason, u64 requested);
#endif

static struct ImmixMutator *_gc_immix_mutator_get(Runtime *runtime);

s32 gc_backend_is_immix(MiniJVM *jvm) {
    return jvm && jvm->collector && jvm->collector->immix_heap;
}

//===============================  object registration  ==================================
/* Registration is a per-thread ArrayList of MemoryBlock pointers. Threads
 * push with the unsafe variant (single writer; the cooperative STW parks
 * them between bytecodes so a push can never interleave with the GC's
 * splice). The old external GcObjectLink chain cost one node allocation
 * plus pointer-chasing per object on every walk; the contiguous array
 * prefetches and compacts in place. */

static void _gc_append_thread_name(Runtime *runtime, Utf8String *ustr) {
    if (!runtime || !runtime->thrd_info || !runtime->thrd_info->jthread) return;
    Instance *jarr_name = jthread_get_name_value(runtime->jvm, runtime->thrd_info->jthread);
    if (jarr_name && jarray_length(jarr_name) > 0) {
        unicode_2_utf8((u16 *) jarray_body(jarr_name), ustr, jarray_length(jarr_name));
    }
}

static Utf8String *_gc_build_thread_dump(GcCollector *collector) {
    if (!collector || !collector->jvm || !collector->jvm->thread_list) return NULL;
    MiniJVM *jvm = collector->jvm;
    Utf8String *dump = utf8_create();
    s32 len;
    s32 i;
    if (!dump) return NULL;

    spin_lock(&jvm->thread_list->spinlock);
    len = jvm->thread_list->length;
    spin_unlock(&jvm->thread_list->spinlock);

    for (i = 0; i < len; i++) {
        Runtime *runtime = threadlist_get(jvm, i);
        if (!runtime || !runtime->thrd_info) {
            continue;
        }
        utf8_append_c(dump, "[Thread #");
        utf8_append_s64(dump, i, 10);
        utf8_append_c(dump, " name=");
        _gc_append_thread_name(runtime, dump);
        utf8_append_c(dump, " status=");
        utf8_append_s64(dump, runtime->thrd_info->thread_status, 10);
        utf8_append_c(dump, " suspend=");
        utf8_append_s64(dump, runtime->thrd_info->suspend_count, 10);
        utf8_append_c(dump, " blocking=");
        utf8_append_s64(dump, runtime->thrd_info->is_blocking, 10);
        utf8_append_c(dump, " daemon=");
        utf8_append_s64(dump, runtime->thrd_info->jthread ? jthread_get_daemon_value(runtime->thrd_info->jthread, runtime) : 0, 10);
        utf8_append_c(dump, "]\n");
        if (runtime->thrd_info->thread_status == THREAD_STATUS_ZOMBIE) {
            utf8_append_c(dump, "    <zombie>\n\n");
            continue;
        }
        getRuntimeStack(runtime, dump);
        utf8_append_c(dump, "\n");
    }
    return dump;
}

static void _gc_push_history_to_java(GcCollector *collector, s64 iter, s64 mem_total, s64 time_stopWorld, s64 time_gc, Utf8String *threads_dump) {
    if (!collector || !collector->runtime) return;
    Runtime *runtime = collector->runtime;
    Utf8String *className = utf8_create_c("org/mini/vm/VmUtil");
    Utf8String *methodName = utf8_create_c("gcPushHistory");
    Utf8String *methodType = utf8_create_c("(Ljava/lang/String;Ljava/lang/String;)V");
    MethodInfo *mi = find_methodInfo_by_name(className, methodName, methodType, NULL, runtime);
    if (mi) {
        char msg[1024];
        s64 ts_ms = currentTimeMillis();
#if __JVM_PRI_ALLOC__
        size_t elapsed_msecs = 0, user_msecs = 0, system_msecs = 0;
        size_t current_rss = 0, peak_rss = 0;
        size_t current_commit = 0, peak_commit = 0;
        size_t page_faults = 0;
        mi_process_info(&elapsed_msecs, &user_msecs, &system_msecs,
                        &current_rss, &peak_rss,
                        &current_commit, &peak_commit, &page_faults);
        snprintf(msg, sizeof(msg),
                 "%lld|gc obj: %lld->%lld heap: %lld->%lld jitcode: %lld stop_world: %lld gc:%lld rss=%zu peak_rss=%zu commit=%zu peak_commit=%zu page_faults=%zu",
                 ts_ms, iter, collector->obj_count, mem_total, collector->obj_heap_size, collector->jit_heap_size, time_stopWorld, time_gc,
                 current_rss, peak_rss, current_commit, peak_commit, page_faults);
#else
        snprintf(msg, sizeof(msg),
                 "%lld|gc obj: %lld->%lld heap: %lld->%lld jitcode: %lld stop_world: %lld gc:%lld",
                 ts_ms, iter, collector->obj_count, mem_total, collector->obj_heap_size, collector->jit_heap_size, time_stopWorld, time_gc);
#endif
        Utf8String *umsg = utf8_create_c(msg);
        Instance *jmsg = jstring_create(umsg, runtime);
        if (jmsg) {
            Instance *jthreads = threads_dump ? jstring_create(threads_dump, runtime) : NULL;
            s32 jmsg_held = instance_hold_to_thread(jmsg, runtime) == 0;
            s32 jthreads_held = 0;
            if (jmsg_held && jthreads) {
                jthreads_held = instance_hold_to_thread(jthreads, runtime) == 0;
            }
            s32 roots_ok = jmsg_held && (!jthreads || jthreads_held);
            if (roots_ok) {
                push_ref(runtime->stack, jmsg);
                push_ref(runtime->stack, jthreads);
                s32 ret = execute_method_impl(mi, runtime);
                if (ret == RUNTIME_STATUS_EXCEPTION) {
                    print_exception(runtime);
                }
            }
            if (jthreads_held) {
                instance_release_from_thread(jthreads, runtime);
            }
            if (jmsg_held) instance_release_from_thread(jmsg, runtime);
        }
        utf8_destroy(umsg);
    }
    utf8_destroy(className);
    utf8_destroy(methodName);
    utf8_destroy(methodType);
}

/**
 * Creates a garbage collection thread.
 *
 * The collection method works as follows:
 * When an object is created, it is registered with the garbage collector and included in its monitoring system.
 *
 * The objects registered include:
 * - Class objects
 * - Instance objects (including array objects)
 *
 * During garbage collection, the garbage collection thread collects objects from the `collector->header` linked list.
 * The collection process involves marking objects that are not referenced by any thread, directly destroying them,
 * and freeing their memory.
 *
 * The garbage collection thread will pause all currently executing Java threads. Once collection is complete,
 * the paused threads are resumed.
 *
 * Runtime objects in the JDWP debugging thread are not eligible for garbage collection.
 *
 * Collection steps:
 *
 * 1. Stop the world (pause all Java threads).
 * 2. Add all register/hold/release operations to a temporary linked list.
 * 3. Copy all runtime references.
 * 4. Mark objects referenced by threads.
 * 5. Resume the world (resume all Java threads).
 * 6. Release the memory of unmarked objects.
 * 7. Move the temporary linked list back to the main list.
 *
 * @return Error code
 */


s32 gc_create(MiniJVM *jvm) {
    GcCollector *collector = jvm_calloc(sizeof(GcCollector));
    if (!collector) jvm_fatal_oom("gc-collector", sizeof(GcCollector));
    jvm->collector = collector;
    collector->jvm = jvm;
    if (gc_wakeup_init(&collector->wakeup) != thrd_success) {
        jvm_fatal_oom("gc-wakeup-init", sizeof(GcWakeup));
    }
    collector->objs_holder = hashset_create();
    collector->objs_2_count = hashtable_create(UNICODE_STR_HASH_FUNC, UNICODE_STR_EQUALS_FUNC);

    collector->runtime_refer_copy = arraylist_create(256);
    collector->classic_pending = arraylist_create(64);
    collector->side_weakrefs = arraylist_create(16);
    collector->side_finalizable = arraylist_create(16);
    collector->side_capturable = arraylist_create(16);
    collector->objs_array = arraylist_create(256);
    collector->objs_stage = arraylist_create(256);

    collector->immix_pending_finalize = arraylist_create(64);
    collector->immix_pending_enqueue = arraylist_create(64);
    collector->immix_pending_runtimes = arraylist_create(64);
    collector->immix_pending_loaders = arraylist_create(64);
    if (!collector->objs_holder || !collector->objs_2_count ||
        !collector->runtime_refer_copy || !collector->classic_pending ||
        !collector->objs_array || !collector->objs_stage ||
        !collector->side_weakrefs || !collector->side_finalizable ||
        !collector->side_capturable ||
        !collector->immix_pending_finalize || !collector->immix_pending_enqueue ||
        !collector->immix_pending_runtimes || !collector->immix_pending_loaders) {
        jvm_fatal_oom("gc-core-metadata", 0);
    }
    collector->gc_request = 0;
    collector->gc_request_reason = IMMIX_GC_EXPLICIT;
    collector->gc_requested_bytes = 0;
    collector->gc_gen = 0;
    collector->gc_draining = 0;

    /*
     * Default to non-moving Immix with exact gap reuse. immix-move enables the moving
     * block backend. MINI_JVM_GC=malloc (or -Xgcmalloc) restores the classic
     * per-object jvm_calloc collector for A/B comparison.
     */
    {
        ImmixConfig config;
        const c8 *backend = jvm->gc_backend ? jvm->gc_backend : getenv("MINI_JVM_GC");
        immix_config_init(&config);
        if (backend && (strcmp(backend, "malloc") == 0 || strcmp(backend, "MALLOC") == 0)) {
            /* The A/B fallback must use the original linked-list collector.
             * Merely creating a malloc-backed ImmixHeap makes the pointer-based
             * backend checks select the Phase-B traversal, which cannot enumerate
             * or sweep malloc objects. */
            collector->immix_heap = NULL;
            jvm_printf("[INFO] gc backend : classic malloc\n");
        } else {
            config.backend = IMMIX_BACKEND_BLOCK;
            const char *interval = getenv("MINI_JVM_IMMIX_JAVA_GC_MS");
            collector->java_gc_interval_ms = 30000;
            if (interval && *interval >= '0' && *interval <= '9') {
                char *end;
                errno = 0;
                long ms = strtol(interval, &end, 10);
                if (!errno && !*end && ms <= INT32_MAX) collector->java_gc_interval_ms = ms;
            }
            const char *line = getenv("MINI_JVM_IMMIX_LINE");
            const char *align = getenv("MINI_JVM_IMMIX_ALIGN");
            const char *threads = getenv("MINI_JVM_IMMIX_THREADS");
            if (line && (!strcmp(line, "16") || !strcmp(line, "32") || !strcmp(line, "64") ||
                         !strcmp(line, "128") || !strcmp(line, "256"))) config.line_size = (u32) atoi(line);
            if (align && !strcmp(align, "16")) config.object_alignment = 16;
            const char *exact = getenv("MINI_JVM_IMMIX_EXACT");
            /* Exact indexes reuse line_state only in the supported layout.
             * MINI_JVM_IMMIX_EXACT=0 restores whole-line allocation. */
            if ((!backend || strcmp(backend, "immix-move")) && (!exact || strcmp(exact, "0")) &&
                config.block_size == 32768 && config.line_size == 64 && config.object_alignment == 8) {
                const char *check = getenv("MINI_JVM_IMMIX_EXACT_VERIFY");
                config.exact_holes = check && !strcmp(check, "1") ? 2 : 1;
            }
            collector->mark_threads = 1;
#if (defined(_MSC_VER) || defined(__GNUC__)) && !_JVM_DEBUG_GARBAGE_DUMP
            collector->mark_threads = 4;
            if (threads && (!strcmp(threads, "1") || !strcmp(threads, "2") || !strcmp(threads, "4")))
                collector->mark_threads = (u8) atoi(threads);
#endif
            ImmixVmOps vm_ops;
            size_t heap_limit = jvm->max_heap_size > 0
                                    ? (size_t) jvm->max_heap_size
                                    : 0;

            config.heap_limit = heap_limit;
            if (heap_limit != 0 && heap_limit < config.initial_chunk_size) {
                config.initial_chunk_size = heap_limit -
                                            heap_limit % config.block_size;
            }
            memset(&vm_ops, 0, sizeof(vm_ops));
            vm_ops.context = jvm;
            vm_ops.request_collection = _gc_request_collection;
            if (immix_heap_create(jvm, &config, NULL, &vm_ops,
                                  (ImmixHeap **) &collector->immix_heap) != IMMIX_OK) {
                jvm_printf("[WARN] immix heap create failed, fallback to malloc backend\n");
                collector->immix_heap = NULL;
            } else {
                collector->move_enabled = backend && !strcmp(backend, "immix-move");
                const char *trace = getenv("MINI_JVM_MOVE_TRACE");
                collector->move_trace = trace && !strcmp(trace, "1");
                if (collector->move_trace)
                    jvm_printf("[IMMIX] line=%u align=%u workers=%u exact=%d verify_exact=%d\n",
                               (u32)config.line_size, (u32)config.object_alignment, collector->mark_threads,
                               config.exact_holes != 0, config.exact_holes == 2);
                if (collector->move_enabled) {
                    const char *verify = getenv("MINI_JVM_MOVE_VERIFY");
                    collector->move_verify = verify && !strcmp(verify, "1");
                    jvm_printf("[INFO] Immix selective evacuation enabled\n");
                }
                const ImmixConfig *actual = immix_heap_config(
                    (ImmixHeap *) collector->immix_heap);
                jvm_printf("[INFO] gc backend : immix block heap soft=%lld KB max=%lld KB reserve=%lld KB\n",
                           (s64) (actual->heap_limit / 1024),
                           (s64) (jvm->max_vm_memory / 1024),
                           (s64) (actual->emergency_reserve_size / 1024));
            }
        }
    }

    collector->runtime = runtime_create(jvm);
    if (!collector->runtime || !collector->runtime->thrd_info) {
        jvm_fatal_oom("gc-runtime", sizeof(Runtime));
    }
    collector->runtime->thrd_info->type = THREAD_TYPE_GC;
    collector->_garbage_thread_status = GARBAGE_THREAD_PAUSE;
    thread_lock_init(&jvm->threadlock);
    spin_init(&collector->pin_lock, 0);
    spin_init(&jvm->monitor_create_lock, 0);

    collector->lastgc = currentTimeMillis();
    collector->dump_flag = 0;
    collector->dump_path = NULL;
    collector->dump_flags = 0;
    collector->dump_rc = 0;
    collector->stw_total_ns = 0;

    s32 rc = thrd_create(&collector->garbage_thread, _gc_thread_run, collector);
    if (rc != thrd_success) {
        jvm_printf("ERROR: garbage thread can't create is %d\n", rc);
    }
    return 0;
}

void gc_destroy(MiniJVM *jvm) {
    GcCollector *collector = jvm->collector;
    gc_stop(collector);
    vm_share_lock(jvm);
    while (collector->_garbage_thread_status != GARBAGE_THREAD_DEAD) {
        vm_share_timedwait(jvm, 100);
    }
    vm_share_unlock(jvm);
    //
    _garbage_clear(collector);
    //

    /* Detach the GC thread's mutator while its heap and block lists are still
     * alive. Destroying the heap first leaves runtime_destroy() dereferencing
     * a freed ImmixHeap through thrd_info->immix_mutator. */
    runtime_destroy(collector->runtime);
    collector->runtime = NULL;

    if (collector->immix_heap) {
        immix_heap_destroy((ImmixHeap *) collector->immix_heap);
        collector->immix_heap = NULL;
    }
    arraylist_destroy(collector->immix_pending_finalize);
    arraylist_destroy(collector->immix_pending_enqueue);
    arraylist_destroy(collector->immix_pending_runtimes);
    arraylist_destroy(collector->immix_pending_loaders);
    arraylist_destroy(collector->classic_pending);
    arraylist_destroy(collector->side_weakrefs);
    arraylist_destroy(collector->side_finalizable);
    arraylist_destroy(collector->side_capturable);
    arraylist_destroy(collector->objs_array);
    arraylist_destroy(collector->objs_stage);
    if (collector->marks.items) {
        jvm_free(collector->marks.items);
        memset(&collector->marks, 0, sizeof(collector->marks));
    }
    collector->objs_array = NULL;
    collector->objs_stage = NULL;

    hashset_destroy(collector->objs_holder);
    collector->objs_holder = NULL;

    arraylist_destroy(collector->runtime_refer_copy);
    hashtable_destroy(collector->objs_2_count);
    if (collector->dump_path) {
        utf8_destroy(collector->dump_path);
        collector->dump_path = NULL;
    }

    //
    gc_wakeup_destroy(&collector->wakeup);
    jvm_free(collector);
    jvm->collector = NULL;
}


//=========================   immix backend helpers   =========================

static struct ImmixMutator *_gc_immix_mutator_get(Runtime *runtime) {
    JavaThreadInfo *ti = runtime->thrd_info;
    GcCollector *collector = runtime->jvm->collector;

    if (!ti->immix_mutator) {
        spin_lock(&collector->lock);
        if (!ti->immix_mutator) {
            // double check under the collector lock
            immix_mutator_attach((ImmixHeap *) collector->immix_heap, ti,
                                 (ImmixMutator **) &ti->immix_mutator);
        }
        spin_unlock(&collector->lock);
    }
    return (struct ImmixMutator *) ti->immix_mutator;
}

static inline void *gc_allocate(Runtime *runtime, s32 insSize, ImmixObjectKind kind,
                                JClass *safepoint_class) {
    GcCollector *collector = runtime->jvm->collector;

    if (insSize <= 0) return NULL;

    /* The Immix heap enforces its own heap_limit (= Xmx) on every slow
     * path; an external tracked-total check here would only add shared
     * cache-line traffic to the allocation fast path.  The java-heap share
     * of the tracked total is synced once per collection cycle instead. */

    if (collector->immix_heap) {
        struct ImmixMutator *mutator = _gc_immix_mutator_get(runtime);
        void *mem;
        if (!mutator) return NULL;
        mem = immix_alloc((ImmixMutator *) mutator, (size_t) insSize,
                          kind);
        if (!mem && safepoint_class) {
            instance_hold_to_thread((Instance *) safepoint_class, runtime);
            mem = immix_alloc_at_safepoint(mutator, (size_t) insSize, kind);
            instance_release_from_thread((Instance *) safepoint_class, runtime);
        } else if (!mem) {
            mem = immix_alloc_slow((ImmixMutator *) mutator, (size_t) insSize,
                                   kind);
        }
        /* No per-object tracked-total accounting here: one global atomic RMW
         * per allocation serialized the mutators.  The java-heap share of
         * the tracked total is reconciled once per collection cycle from
         * immix live_bytes (see _gc_immix_collect); the immix heap keeps
         * enforcing its own limit on every slow path.  Recycled block
         * memory is zeroed by the allocator itself (zero_on_allocate). */
        return mem;
    }
#if __JVM_PRI_ALLOC__
    /* malloc backend: Xmx is a SOFT budget - crossing its trigger only
     * nudges the GC thread (one nudge per cycle, no mutator stall).
     * Blocking and a clean NULL are reserved for the final hard ceiling
     * (max_vm_memory). */
    if (pri_alloc_would_exceed((size_t) insSize)) {
        if (pri_alloc_over_hard_ceiling((size_t) insSize)) {
            if (_gc_request_collection(runtime->jvm, runtime->thrd_info,
                                       IMMIX_GC_HEAP_LIMIT,
                                       (size_t) insSize) != IMMIX_OK ||
                pri_alloc_over_hard_ceiling((size_t) insSize)) {
                return NULL;
            }
        } else {
            _gc_request_collection_async(runtime->jvm, IMMIX_GC_HEAP_LIMIT,
                                         (size_t) insSize);
        }
    }
#endif
    return jvm_calloc(insSize);
}

void gc_notify_memory_pressure(MiniJVM *jvm, s32 pressure_level) {
    if (gc_backend_is_immix(jvm)) {
        immix_notify_memory_pressure((ImmixHeap *) jvm->collector->immix_heap,
                                     (ImmixMemoryPressure) pressure_level);
    }
}

void *gc_obj_alloc(Runtime *runtime, s32 size, ImmixObjectKind kind) {
    return gc_allocate(runtime, size, kind, NULL);
}

void *gc_alloc_instance_at_safepoint(Runtime *runtime, s32 size, JClass *clazz) {
    return gc_allocate(runtime, size, IMMIX_OBJECT_INSTANCE, clazz);
}

void *gc_alloc_array_at_safepoint(Runtime *runtime, s32 size, JClass *clazz) {
    return gc_allocate(runtime, size, IMMIX_OBJECT_ARRAY, clazz);
}

static s32 _gc_immix_is_live(void *context, MemoryBlock *object) {
    GcCollector *collector = (GcCollector *) context;
    return object->garbage_mark == collector->mark_cnt && object->clazz != NULL;
}

static void _gc_immix_before_reclaim(void *context, MemoryBlock *object) {
    (void) context;
    jthreadlock_destroy(object);
}

/* Merge even when a wakeup is already pending. Return the generation
 * that will consume this request, not an older cycle finishing its drain. */
static s64 _gc_queue_request(GcCollector *collector, ImmixCollectionReason reason,
                             size_t requested_bytes) {
    spin_lock(&collector->lock);
    /* Check and enqueue under the same lock. A hint must never overwrite
     * a waiting allocator's reason or leave a delayed collection behind. */
    if (reason == IMMIX_GC_JAVA) {
        s64 elapsed = currentTimeMillis() - collector->last_completed_ms;
        if (collector->gc_request || (collector->java_gc_interval_ms &&
            (collector->gc_draining || (collector->gc_gen && elapsed >= 0 &&
             elapsed < collector->java_gc_interval_ms)))) {
            collector->explicit_ignored++;
            spin_unlock(&collector->lock);
            return 0;
        }
        collector->explicit_accepted++;
    }
    s32 wake = !collector->gc_request;
    s64 target = collector->gc_gen + 1 + collector->gc_draining;
    collector->gc_request = 1;
    if (reason == IMMIX_GC_HEAP_LIMIT ||
        collector->gc_request_reason != IMMIX_GC_HEAP_LIMIT) {
        collector->gc_request_reason = reason;
    }
    if (requested_bytes > collector->gc_requested_bytes) {
        collector->gc_requested_bytes = requested_bytes;
    }
    spin_unlock(&collector->lock);
    //Retain the wakeup even if the GC has not entered its idle wait yet.
    //The collector lock is released before taking the independent wake lock.
    if (wake) gc_wakeup_notify(&collector->wakeup);
    return target;
}

static void _gc_request_collection_async(MiniJVM *jvm,
                                         ImmixCollectionReason reason,
                                         size_t requested_bytes) {
    if (jvm && jvm->collector) _gc_queue_request(jvm->collector, reason, requested_bytes);
}

/* Both collectors consume gc_request and signal a completed cycle. Keep
 * lastgc owned by the GC thread, including on 32-bit targets. */
void gc_request_java(MiniJVM *jvm) {
    if (gc_backend_is_immix(jvm))
        _gc_request_collection_async(jvm, IMMIX_GC_JAVA, 0);
    else
        gc_request_explicit(jvm);
}

void gc_request_explicit(MiniJVM *jvm) {
    if (jvm && jvm->collector) {
        _gc_request_collection_async(jvm, IMMIX_GC_EXPLICIT, 0);
    }
}

static ImmixResult _gc_request_collection(void *context,
                                          JavaThreadInfo *requesting_thread,
                                          ImmixCollectionReason reason,
                                          size_t requested_bytes) {
    MiniJVM *jvm = (MiniJVM *) context;
    GcCollector *collector = jvm->collector;
    if (!collector) return IMMIX_ERR_INVALID_STATE;
    s64 target = _gc_queue_request(collector, reason, requested_bytes);
    JavaThreadInfo *ti = requesting_thread;
    /* NULL denotes a native allocation with unpublished C temporaries. */
    if (!ti || ti->type != THREAD_TYPE_NORMAL || ti->no_pause || ti->is_blocking ||
        ti->is_stop || ti->thread_status != THREAD_STATUS_RUNNING ||
        collector->_garbage_thread_status != GARBAGE_THREAD_NORMAL) {
        return IMMIX_ERR_OUT_OF_MEMORY;
    }

    vm_share_lock(jvm);
    /* Never release an outer VM transaction to wait for memory. */
    if (jvm->vm_share_depth != 1) {
        vm_share_unlock(jvm);
        return IMMIX_ERR_OUT_OF_MEMORY;
    }
    s64 deadline = nanoTime() + 5000000000LL;
    ImmixResult result = IMMIX_ERR_OUT_OF_MEMORY;
    ti->is_blocking = 1;
    vm_share_notifyall(jvm);
    for (;;) {
        spin_lock(&collector->lock);
        s32 completed = collector->gc_gen >= target;
        spin_unlock(&collector->lock);
        if (completed) {
            result = IMMIX_OK;
            break;
        }
        if (collector->exit_flag || ti->is_stop || nanoTime() >= deadline ||
            collector->_garbage_thread_status != GARBAGE_THREAD_NORMAL) break;
        vm_share_timedwait(jvm, 20);
    }
    /* Reacquiring vm_share excludes the STW snapshot even on timeout. */
    ti->is_blocking = 0;
    vm_share_unlock(jvm);
    return result;
}

/* While stopped, transfer pending requests to this cycle. Once Java
 * resumes, any new request must survive completion of the current drain. */
static void _gc_consume_request(GcCollector *collector, ImmixCollectionReason *reason,
                                size_t *requested) {
    spin_lock(&collector->lock);
    if (collector->gc_request) *reason = collector->gc_request_reason;
    *requested = collector->gc_requested_bytes;
    collector->gc_request = 0;
    collector->gc_request_reason = IMMIX_GC_EXPLICIT;
    collector->gc_requested_bytes = 0;
    collector->gc_draining = 1;
    spin_unlock(&collector->lock);
}

static void _gc_signal_completed_cycle(GcCollector *collector) {
#if __JVM_PRI_ALLOC__
    pri_alloc_clear_gc_request();
    if (collector->immix_heap) collector->tracked_after_gc = pri_alloc_get_live_bytes();
#endif
    spin_lock(&collector->lock);
    collector->last_completed_ms = currentTimeMillis();
    collector->gc_gen++;
    collector->gc_draining = 0;
    spin_unlock(&collector->lock);
    vm_share_notifyall(collector->jvm);
}

#if __JVM_PRI_ALLOC__
static void _gc_malloc_adjust_soft_limit(GcCollector *collector, ImmixCollectionReason reason, u64 requested) {
    const u64 round_unit = 1024ULL * 1024ULL;
    MiniJVM *jvm = collector->jvm;
    u64 used = pri_alloc_get_live_bytes();
    u64 limit = pri_alloc_get_limit();
    u64 ceiling = pri_alloc_get_max_ceiling();
    u64 reserve_threshold;
    u64 grow_20_percent;
    u64 fit_at_80_percent;
    u64 next;

    if (limit == 0) {
        pri_alloc_clear_gc_request();
        return;
    }
    if (ceiling == 0 || ceiling < limit) ceiling = limit;

    if (reason == IMMIX_GC_HEAP_LIMIT) {
        used = requested > UINT64_MAX - used ? UINT64_MAX : used + requested;
    }

    /* The allocation that requested this cycle counts against post-GC free
     * space. Normally grow by 20%; a single large request may require a
     * larger step so that the soft limit does not behave like a hard cap. */
    reserve_threshold = limit - limit / 20;
    if (used >= reserve_threshold && limit < ceiling) {
        grow_20_percent = limit + (limit + 4) / 5;
        fit_at_80_percent = used + (used + 3) / 4;
        next = grow_20_percent > fit_at_80_percent
                   ? grow_20_percent
                   : fit_at_80_percent;
        if (next < ceiling && next <= UINT64_MAX - (round_unit - 1)) {
            next = (next + round_unit - 1) / round_unit * round_unit;
        }
        if (next > ceiling) next = ceiling;
        if (next > limit) {
            pri_alloc_set_max_size((size_t) next);
            jvm->max_heap_size = (s64) next;
            jvm_printf("[INFO] malloc memory soft limit: %llu -> %llu bytes, "
                       "post_gc_used_plus_request=%llu, max=%llu\n",
                       (unsigned long long) limit,
                       (unsigned long long) next,
                       (unsigned long long) used,
                       (unsigned long long) ceiling);
        }
    }

    /* A GC request is edge-triggered. If occupancy remains high, the next
     * allocation re-arms it; an idle VM must not collect every 100 ms. */
    pri_alloc_clear_gc_request();
}
#endif

typedef struct _GcIterImmixData {
    GcHeapObjectIter iter;
    void *data;
} GcIterImmixData;

static s32 _gc_iter_immix_visitor(void *context, MemoryBlock *object,
                                  size_t object_size, ImmixObjectKind kind) {
    GcIterImmixData *wrapper = (GcIterImmixData *) context;
    (void) object_size;
    (void) kind;
    return wrapper->iter(object, wrapper->data);
}

s32 gc_iterate_heap_objects(GcCollector *collector, GcHeapObjectIter iter, void *data) {
    GcIterImmixData wrapper;
    wrapper.iter = iter;
    wrapper.data = data;

    if (collector->immix_heap) {
        ImmixResult result = immix_visit_objects((ImmixHeap *) collector->immix_heap,
                                                 _gc_iter_immix_visitor, &wrapper);
        if (result != IMMIX_OK) return -1;
    }
    // Classic registration array (classes always; every object on the malloc backend).
    {
        ArrayList *list = collector->objs_array;
        s32 i;
        for (i = 0; i < list->length; i++) {
            if (iter((MemoryBlock *) list->data[i], data) != 0) return -1;
        }
    }
    return 0;
}

/* External raw pointers cannot be patched. The table is separate from
 * objs_holder (a set) and from permanent GCFLAG_ADDRESS_EXPOSED pins.
 * A group hashes by its native resource so destruction visits one bucket. */
struct GcPin {
    GcPin *next;
    Instance *owner;
    uintptr_t group;
    u32 refs;
};

static GcPin **gc_pin_bucket(GcCollector *gc, Instance *owner, uintptr_t group) {
    uintptr_t key = group ? group : (uintptr_t) owner;
    return &gc->pins[((key >> 3) ^ (key >> 13)) % GC_PIN_BUCKETS];
}

s32 gc_pin(Runtime *runtime, Instance *owner, uintptr_t group) {
    if (!runtime || !owner || !runtime->thrd_info || runtime->thrd_info->is_blocking) return 0;
    GcCollector *gc = runtime->jvm->collector;
    if (!gc) return 0;
    GcPin **bucket = gc_pin_bucket(gc, owner, group);
    spin_lock(&gc->pin_lock);
    if (gc->pin_refs == UINT32_MAX) {
        spin_unlock(&gc->pin_lock);
        return 0;
    }
    GcPin *p = *bucket;
    while (p && (p->owner != owner || p->group != group)) p = p->next;
    if (!p) {
        p = jvm_malloc(sizeof(GcPin));
        if (!p) {
            spin_unlock(&gc->pin_lock);
            return 0;
        }
        p->owner = owner;
        p->group = group;
        p->refs = 0;
        p->next = *bucket;
        *bucket = p;
        gc->pin_entries++;
    }
    p->refs++;
    gc->pin_refs++;
    spin_unlock(&gc->pin_lock);
    return 1;
}

/* Neither release operation dereferences the old owner. No GC or callback
 * can run under pin_lock. A late release may keep the current snapshot's
 * root for one more cycle, which is safe even for an external thread. */
s32 gc_unpin(MiniJVM *jvm, Instance *owner, uintptr_t group) {
    if (!jvm || !jvm->collector || !owner) return 0;
    GcCollector *gc = jvm->collector;
    spin_lock(&gc->pin_lock);
    GcPin **link = gc_pin_bucket(gc, owner, group);
    while (*link && ((*link)->owner != owner || (*link)->group != group)) link = &(*link)->next;
    GcPin *p = *link;
    if (!p) {
        spin_unlock(&gc->pin_lock);
        return 0;
    }
    gc->pin_refs--;
    if (!--p->refs) {
        *link = p->next;
        gc->pin_entries--;
        jvm_free(p);
    }
    spin_unlock(&gc->pin_lock);
    return 1;
}

void gc_unpin_group(MiniJVM *jvm, uintptr_t group) {
    if (!jvm || !jvm->collector || !group) return;
    GcCollector *gc = jvm->collector;
    spin_lock(&gc->pin_lock);
    GcPin **link = gc_pin_bucket(gc, NULL, group);
    while (*link) {
        GcPin *p = *link;
        if (p->group == group) {
            *link = p->next;
            gc->pin_entries--;
            gc->pin_refs -= p->refs;
            jvm_free(p);
        } else {
            link = &p->next;
        }
    }
    spin_unlock(&gc->pin_lock);
}

static void gc_clear_pins(GcCollector *gc) {
    spin_lock(&gc->pin_lock);
    for (u32 i = 0; i < GC_PIN_BUCKETS; ++i) {
        while (gc->pins[i]) {
            GcPin *p = gc->pins[i];
            gc->pins[i] = p->next;
            jvm_free(p);
        }
    }
    gc->pin_entries = gc->pin_refs = 0;
    spin_unlock(&gc->pin_lock);
}

void _garbage_clear(GcCollector *collector) {
#if _JVM_DEBUG_LOG_LEVEL > 1
    jvm_printf("[INFO]garbage clear start\n");
    jvm_printf("[INFO]objs size :%lld\n", collector->obj_count);
#endif
    MiniJVM *jvm = collector->jvm;

    // Repeat only while making progress. Negative results indicate failure.
    while (_garbage_collect(collector, IMMIX_GC_SHUTDOWN) > 0) {} //collect instance

#if _JVM_DEBUG_LOG_LEVEL > 1
    jvm_printf("[INFO]objs size :%lld\n", collector->obj_count);
    jvm_printf("[INFO]clear class static field \n");
#endif
    gc_clear_pins(collector);
    hashset_clear(collector->objs_holder);
    classloaders_clear_all_static(jvm);
    while (_garbage_collect(collector, IMMIX_GC_SHUTDOWN) > 0) {} //collect classes

#if _JVM_DEBUG_LOG_LEVEL > 1
    jvm_printf("[INFO]objs size :%lld\n", collector->obj_count);
    jvm_printf("[INFO]clear boot classes \n");
#endif
    classloader_remove_all_class(jvm->boot_classloader);
    while (_garbage_collect(collector, IMMIX_GC_SHUTDOWN) > 0) {} //collect classes
    gc_clear_pins(collector); /* shutdown finalizers may have registered new pins */
    classloaders_destroy_all(jvm);

    //
#if _JVM_DEBUG_LOG_LEVEL > 1
    jvm_printf("[INFO]objs size :%lld\n", collector->obj_count);
#endif
    //dump_refer();
}


//Run one collection while the caller holds the JDWP freeze. Called before a
//debugger invoke executes: the invoked method allocates under a paused
//collector, and an allocation slow path there is refused with OOM
//(_gc_request_collection never waits while paused). Collecting HERE is
//race-free: every java thread is parked (is_suspend/is_blocking both count
//as safepoints) and the jdwp runtime has not started executing, so its
//not-yet-handed-over allocations cannot be mis-swept.
void gc_make_room(MiniJVM *jvm) {
    GcCollector *collector = jvm->collector;
    if (!collector)return;
    if (collector->_garbage_thread_status != GARBAGE_THREAD_PAUSE)return;
    //Lazy gate: only pay for a cycle when the immix heuristics actually ask
    //for one (allocation debt / heap-limit trigger / system pressure). An
    //unconditional collection per invoke cost a full STW cycle for every
    //debugger value evaluation while the app sits parked at a breakpoint.
    //1MB is the headroom estimate for typical invoke allocations.
    if (collector->immix_heap &&
        !immix_should_collect((const ImmixHeap *) collector->immix_heap, 1024 * 1024)) {
        return;
    }
    s64 gen_before;
    spin_lock(&collector->lock);
    gen_before = collector->gc_gen;
    spin_unlock(&collector->lock);
    gc_resume(collector);
    _gc_request_collection_async(jvm, IMMIX_GC_EXPLICIT, 0);
    s64 deadline = currentTimeMillis() + 3000;
    while (currentTimeMillis() < deadline) {
        s32 completed;
        spin_lock(&collector->lock);
        completed = collector->gc_gen != gen_before;
        spin_unlock(&collector->lock);
        if (completed)break;
        threadSleep(2);
    }
    gc_pause(collector); //waits out any in-flight cycle
}

void gc_pause(GcCollector *collector) {
    vm_share_lock(collector->jvm);
    collector->_garbage_thread_status = GARBAGE_THREAD_PAUSE;
    while (collector->isgc) {
        vm_share_timedwait(collector->jvm, 100);
    }
    vm_share_unlock(collector->jvm);
}

void gc_resume(GcCollector *collector) {
    vm_share_lock(collector->jvm);
    collector->_garbage_thread_status = GARBAGE_THREAD_NORMAL;
    vm_share_unlock(collector->jvm);
    gc_wakeup_notify(&collector->wakeup);
}

void gc_stop(GcCollector *collector) {
    vm_share_lock(collector->jvm);
    collector->_garbage_thread_status = GARBAGE_THREAD_STOP;
    vm_share_unlock(collector->jvm);
    gc_wakeup_notify(&collector->wakeup);
}

//===============================   inner  ====================================
void _gc_add_obj_count(GcCollector *collector, MemoryBlock *mb) {
    if (mb->type == MEM_TYPE_CLASS) {
        return;
    }
    if (collector->_garbage_thread_status != GARBAGE_THREAD_NORMAL) {
        return;
    }
    if (utf8_equals_c(mb->clazz->name, "javax/microedition/lcdui/Display$SerialCallTimerTask")) {
        s32 debug = 1;
    }
    HashtableValue v = hashtable_get(collector->objs_2_count, mb->clazz->name);
    if (!v) {
        s64 count = 1;
        if (sizeof(void *) == 8) {
            count = count << 32;
            count = count | mb->heap_size;
        }
        hashtable_put(collector->objs_2_count, mb->clazz->name, (HashtableValue) (intptr_t) count);
    } else {
        s64 val = (s64) (intptr_t) v;
        if (sizeof(void *) == 8) {
            s32 pc = (s32) (val >> 32);
            s32 msize = (s32) val;
            pc++;
            val = ((s64) pc) << 32;
            msize += mb->heap_size;
            val = val | msize;
        } else {
            val++;
        }
        hashtable_put(collector->objs_2_count, mb->clazz->name, (HashtableValue) (intptr_t) val);
    }
}


void _gc_print_obj_list(GcCollector *collector) {
    jvm_printf("[INFO]--------------------------types: %d\n", collector->objs_2_count->entries);
    jvm_printf("[INFO] -----count----- ---memo size---  ----name---\n");
    HashtableIterator hti;
    hashtable_iterate(collector->objs_2_count, &hti);
    for (; hashtable_iter_has_more(&hti);) {
        Utf8String *clsName = hashtable_iter_next_key(&hti);
        if (utf8_equals_c(clsName, "javax/microedition/lcdui/Display$SerialCallTimerTask")) {
            s32 debug = 1;
        }
        s64 val = (s64) (intptr_t) hashtable_get(collector->objs_2_count, clsName);
        s32 pc = 0, msize = 0;
        if (sizeof(void *) == 8) {
            pc = (s32) (val >> 32);
            msize = (s32) val;
        } else {
            pc = (s32) val;
        }
        jvm_printf("[INFO] %15d %15d  %s\n", pc, msize, utf8_cstr(clsName));
        //utf8_destroy(clsName);
    }
    hashtable_clear(collector->objs_2_count);
    jvm_printf("[INFO]--------------------------\n");
}

//=============================   debug ===================================

void _gc_get_obj_name(GcCollector *collector, void *memblock, Utf8String *name) {
    MemoryBlock *mb = (MemoryBlock *) memblock;
    if (!mb) {
        utf8_append_c(name, "NULL");
    } else {
        switch (mb->type) {
            case MEM_TYPE_CLASS: {
                utf8_append_c(name, "C");
                JClass *clazz = collector->_garbage_thread_status == GARBAGE_THREAD_NORMAL ? (JClass *) mb : NULL;
                if (clazz)
                    utf8_append(name, clazz->name);
                break;
            }
            case MEM_TYPE_INS: {
                Instance *ins = (Instance *) mb;
                utf8_append_c(name, "L");
                JClass *clazz = collector->_garbage_thread_status == GARBAGE_THREAD_NORMAL ? ins->mb.clazz : NULL;
                if (clazz)
                    utf8_append(name, clazz->name);
                utf8_append_c(name, ";");
                break;
            }
            case MEM_TYPE_ARR: {
                Instance *arr = (Instance *) mb;

                utf8_append_c(name, "Array{");
                JClass *clazz = collector->_garbage_thread_status == GARBAGE_THREAD_NORMAL ? arr->mb.clazz : NULL;
                if (clazz)
                    utf8_append(name, clazz->name);
                utf8_append_c(name, "}");
                break;
            }
            default:
                utf8_append_c(name, "ERROR");
        }
    }
}


s32 _getMBSize(MemoryBlock *mb) {
    return mb->heap_size;
}

/**
 * For debugging: Print all reference information
 */
void _dump_refer(GcCollector *collector) {
    ArrayList *list = collector->objs_array;
    s32 i;
    for (i = 0; i < list->length; i++) {
        Utf8String *name = utf8_create();
        _gc_get_obj_name(collector, (MemoryBlock *) list->data[i], name);
        jvm_printf("   %s[%llx] \n", utf8_cstr(name), (s64) (intptr_t) list->data[i]);
        utf8_destroy(name);
    }
}

void gc_dump_runtime(GcCollector *collector) {
    s32 i;
    //jvm_printf("thread set size:%d\n", thread_list->length);
    Utf8String *name = utf8_create();
    for (i = 0; i < collector->jvm->thread_list->length; i++) {
        Runtime *runtime = threadlist_get(collector->jvm, i);

        jvm_printf("[INFO]============ runtime dump [%llx] ============\n", (s64) (intptr_t) runtime);
        s32 j;
        StackEntry *entry;
        RuntimeStack *stack = runtime->stack;
        for (j = 0; j < stack_size(stack); j++) {
            entry = stack->store + j;
            if (entry->rvalue) {
                __refer ref = entry->rvalue;
                if (ref) {
                    utf8_clear(name);
                    _gc_get_obj_name(collector, ref, name);
                    jvm_printf("   %s[%llx] \n", utf8_cstr(name), (s64) (intptr_t) ref);
                    utf8_destroy(name);
                }
            }
        }
    }
}


s64 gc_sum_heap(GcCollector *collector) {
    s64 hsize = threadlist_sum_heap(collector->jvm);
    spin_lock(&collector->lock);
    {
        hsize += collector->obj_heap_size;
    }
    spin_unlock(&collector->lock);
    return hsize;
}

//==============================   thread_run() =====================================
/* Only the GC thread reads the post-drain watermark. The allocator tracks
 * Java survivors plus native allocations, separately from Immix debt. */
static s32 gc_allocator_pressure(GcCollector *collector) {
#if __JVM_PRI_ALLOC__
    if (!pri_alloc_should_gc()) return 0;
    if (!collector->immix_heap) return 1;
    u64 limit = pri_alloc_get_limit();
    return immix_pressure_rearmed(collector->tracked_after_gc, pri_alloc_get_live_bytes(),
                                  limit - limit / 5, pri_alloc_get_max_ceiling());
#else
    MiniJVM *jvm = collector->jvm;
    return gc_sum_heap(collector) >= jvm->max_heap_size * jvm->heap_overload_percent / 100;
#endif
}

#if _JVM_DEBUG_LOG_LEVEL > 1
static const char *gc_trigger_name(ImmixCollectionReason trigger) {
    switch (trigger) {
        case IMMIX_GC_ALLOCATION_DEBT: return "allocation_debt";
        case IMMIX_GC_URGENT_DEBT: return "urgent_debt";
        case IMMIX_GC_HEAP_LIMIT: return "heap_limit";
        case IMMIX_GC_HEAP_OCCUPANCY: return "heap_occupancy";
        case IMMIX_GC_NATIVE_PRESSURE: return "native_pressure";
        case IMMIX_GC_MEMORY_PRESSURE: return "memory_pressure";
        case IMMIX_GC_JAVA: return "java_explicit";
        case IMMIX_GC_SHUTDOWN: return "shutdown";
        case IMMIX_GC_EXPLICIT: return "vm_explicit";
        default: return "none";
    }
}
#endif

s32 _gc_thread_run(void *para) {
    GcCollector *collector = (GcCollector *) para;
    MiniJVM *jvm = collector->jvm;
    s32 sleep_time = 100;

    while (1) {
        s64 cur_mil = currentTimeMillis();

        if (collector->_garbage_thread_status == GARBAGE_THREAD_STOP) {
            break;
        }
        if (collector->dump_flag == 1) {
            _garbage_collect(collector, IMMIX_GC_EXPLICIT);
            collector->lastgc = cur_mil;
            continue;
        }
        if (collector->_garbage_thread_status == GARBAGE_THREAD_PAUSE) {
            gc_wakeup_wait(&collector->wakeup, sleep_time);
            continue;
        }
        spin_lock(&collector->lock);
        s32 requested = collector->gc_request;
        ImmixCollectionReason trigger = requested ? collector->gc_request_reason : IMMIX_GC_NONE;
        spin_unlock(&collector->lock);
        if (!requested && collector->immix_heap)
            trigger = immix_collection_trigger(collector->immix_heap, 0);

        /* Java hints were throttled at enqueue. All queue entries, including
         * synchronous waiters, bypass the ordinary start-to-start throttle. */
        s64 since_gc = cur_mil - collector->lastgc;
        if (!requested && since_gc < sleep_time && trigger != IMMIX_GC_URGENT_DEBT &&
            trigger != IMMIX_GC_MEMORY_PRESSURE) {
            s32 remaining = since_gc > 0 ? sleep_time - (s32) since_gc : sleep_time;
            gc_wakeup_wait(&collector->wakeup, remaining);
            continue;
        }
        if (trigger == IMMIX_GC_NONE && gc_allocator_pressure(collector))
            trigger = IMMIX_GC_NATIVE_PRESSURE;
        if (trigger != IMMIX_GC_NONE ||
            (!collector->immix_heap && since_gc > jvm->garbage_collect_period_ms)) {
            _garbage_collect(collector, trigger);
            collector->lastgc = cur_mil;
        } else {
            gc_wakeup_wait(&collector->wakeup, sleep_time);
        }
    }
    collector->_garbage_thread_status = GARBAGE_THREAD_DEAD;
    thrd_exit(0);
    return 0;
}


//===============================   immix collect  ==================================

/* Decide before re-marking finalizable objects. Clear dead targets even
 * when the reference itself could later be revived by a finalizer. Only a
 * reachable Reference may be enqueued: otherwise a live ReferenceQueue
 * resurrects detached WeakHashMap entries and their strong values. */
static s32 _gc_clear_weak_target(GcCollector *collector, MemoryBlock *mb) {
    c8 *slot = getInstanceFieldPtr((Instance *) mb, collector->jvm->shortcut.reference_target);
    Instance *target = getFieldRefer(slot);
    if (!target || target->mb.garbage_mark == collector->mark_cnt) return 0;
    setFieldRefer(slot, NULL);
    return mb->garbage_mark == collector->mark_cnt;
}

typedef struct _ImmixPendingData {
    GcCollector *collector;
    s32 finalized;
    s32 enqueued;
    s32 failed;
} ImmixPendingData;


/*
 * Phase-B decision pass: objects that must survive this cycle are selected
 * here; the actual finalize()/enqueue Java calls run after the world resumes.
 */
/* Side-list registration helpers (immix backend only). Checked pushes -
 * failure follows the allocation-fatal policy. Registration runs on mutator
 * threads inside instance_create, so the push MUST take the list spinlock
 * (_gc_side_compact may stay lock-free: it runs under STW with every
 * registrar suspended). */
static void _gc_side_register(Instance *ins, ArrayList *list) {
    if (!ins) return;
    if (!arraylist_push_back(list, ins)) {
        jvm_fatal_oom("gc-side-list", sizeof(void *));
    }
}

void gc_side_register_instance_immix(GcCollector *collector, Instance *ins) {
    if (!collector || !ins) return;
    if (GCFLAG_WEAKREFERENCE_GET(ins->mb.gcflag)) {
        _gc_side_register(ins, collector->side_weakrefs);
    }
    if (ins->mb.clazz->finalizeMethod) {
        _gc_side_register(ins, collector->side_finalizable);
    }
    if (GCFLAG_JLOADER_GET(ins->mb.gcflag)) {
        _gc_side_register(ins, collector->side_capturable);
    }
}

void gc_side_register_instance(Runtime *runtime, Instance *ins) {
    if (!runtime || !ins || !runtime->jvm) return;
    if (!gc_backend_is_immix(runtime->jvm)) return;
    gc_side_register_instance_immix(runtime->jvm->collector, ins);
}

void gc_side_register_jthread_for_jvm(MiniJVM *jvm, Instance *ins) {
    if (!jvm || !ins || !jvm->collector) return;
    if (!gc_backend_is_immix(jvm)) return;
    if (!arraylist_push_back(jvm->collector->side_capturable, ins)) {
        jvm_fatal_oom("gc-side-list", sizeof(void *));
    }
}

/* Drop entries whose storage died this cycle (garbage_mark != current epoch).
 * All objects are still valid here: called after the pending re-mark and
 * before the sweep reclaims storage. */
static void _gc_side_compact(GcCollector *collector, ArrayList *list) {
    s32 w = 0;
    s32 i;
    for (i = 0; i < list->length; i++) {
        MemoryBlock *mb = arraylist_get_value(list, i);
        if (mb->garbage_mark == collector->mark_cnt) {
            if (w != i) {
                list->data[w] = list->data[i];
            }
            w++;
        }
    }
    while (list->length > w) {
        arraylist_pop_back_unsafe(list);
    }
}

/*
 * Drop side-list entries whose object memory was already reclaimed and
 * recycled (the entry outlived its object); the scans below must never
 * dereference such a stale address.  Valid entries are exact immix object
 * starts (or large objects); anything else is garbage from reuse.
 */
static void _gc_side_list_scrub(GcCollector *collector, ArrayList *list) {
    ImmixHeap *heap = (ImmixHeap *) collector->immix_heap;
    s32 w = 0;
    s32 i;
    if (!heap) return; /* classic backend: side lists follow block lifetime */
    for (i = 0; i < list->length; i++) {
        MemoryBlock *mb = (MemoryBlock *) arraylist_get_value(list, i);
        if (!immix_is_object_start(heap, mb) && !immix_is_large_object(heap, mb)) {
            jvm_printf("[WARN] gc side list stale entry %llx dropped\n",
                       (s64) (intptr_t) mb);
            continue;
        }
        if (w != i) {
            list->data[w] = list->data[i];
        }
        w++;
    }
    while (list->length > w) {
        arraylist_pop_back_unsafe(list);
    }
}

/* The ordinary collector accepts blocking native threads as stopped.
 * Evacuation has a stronger handshake: only parked Java polls, with no
 * native caller that might retain an interior pointer across a callback. */
static const char *gc_move_blocker(GcCollector *gc) {
    MiniJVM *jvm = gc->jvm;
    if (gc->_garbage_thread_status != GARBAGE_THREAD_NORMAL ||
        jvm->jvm_state != JVM_STATUS_RUNNING || !jvm->thread_list->length) return "inactive";
    if (jvm->jdwp_enable || gc->dump_flag) return "debug";
    if (ATOMIC_LOAD_ACQUIRE32(&gc->move_disabled)) return "external";
    for (s32 i = 0; i < jvm->thread_list->length; ++i) {
        Runtime *r = threadlist_get(jvm, i);
        JavaThreadInfo *ti = r->thrd_info;
        // Only an explicitly idle, empty callback stack can be ignored.
        // Its owning thread must reacquire vm_share before touching Java.
        if (ti->callback_idle && ti->is_blocking && !ti->callback_depth &&
            !r->son && !r->method && !stack_size(r->stack) &&
            ti->thread_status == THREAD_STATUS_RUNNING) continue;
        if (!ti->is_suspend || ti->is_blocking || !ti->at_java_poll ||
            ti->thread_status != THREAD_STATUS_RUNNING) return "unpublished";
        for (; r; r = r->son) {
            if (r->method && r->method->is_native) return "native";
        }
    }
    return NULL;
}

/* Leave every direct runtime root in place, including temporary C holds,
 * stack aliases in generated code, monitors and address-keyed VM tables.
 * Only the root itself is pinned. Its outgoing edges are still writable. */
static void gc_pin_roots(GcCollector *gc) {
    ImmixHeap *heap = gc->immix_heap;
    ArrayList *roots = gc->runtime_refer_copy;
    for (s32 i = 0; i < roots->length; ++i) immix_pin_block(heap, roots->data[i]);
    HashsetIterator hi;
    hashset_iterate(gc->objs_holder, &hi);
    while (hashset_iter_has_more(&hi)) immix_pin_block(heap, hashset_iter_next_key(&hi));
    for (s32 i = 0; i < gc->jvm->classloaders->length; ++i) {
        PeerClassLoader *loader = gc->jvm->classloaders->data[i];
        immix_pin_block(heap, loader->jloader);
        immix_pin_block(heap, loader->parent);
    }
    HashtableIterator strings;
    hashtable_iterate(gc->jvm->table_jstring_const, &strings);
    while (hashtable_iter_has_more(&strings)) immix_pin_block(heap, hashtable_iter_next_value(&strings));
    for (s32 i = 0; i < gc->objs_array->length; ++i) {
        MemoryBlock *mb = gc->objs_array->data[i];
        if (mb->type == MEM_TYPE_CLASS && mb->garbage_mark == gc->mark_cnt) {
            JClass *cl = (JClass *) mb;
            immix_pin_block(heap, cl->ins_class); /* may be embedded in JIT code */
            immix_pin_block(heap, cl->jloader);
        }
    }
}

typedef struct GcFixup {
    GcCollector *gc;
    ImmixMoveStats *stats;
    s32 verify;
} GcFixup;

static void gc_move_fatal(void) {
    jvm_printf("[ERROR] Immix evacuation invariant failed\n");
    abort(); /* never resume a partially rewritten heap */
}

/* Fields need not be naturally aligned. Weak target slots are ordinary
 * slots here: dead targets have already been cleared, and this pass never
 * marks anything. */
static inline void gc_fix_slot(GcFixup *fix, void *slot) {
    MemoryBlock *ref;
    memcpy(&ref, slot, sizeof(ref));
    if (!ref) return;
    if (fix->verify) {
        ImmixHeap *heap = fix->gc->immix_heap;
        if ((!immix_is_object_start(heap, ref) && !immix_is_large_object(heap, ref)) ||
            ref->garbage_mark != fix->gc->mark_cnt || (ref->gcflag & GCFLAG_WORD_MASK) >= GCWORD_FORWARDED)
            gc_move_fatal();
    } else if ((ref->gcflag & GCFLAG_WORD_MASK) == GCWORD_FORWARDED) {
        ref = (MemoryBlock *) ref->mark_word;
        memcpy(slot, &ref, sizeof(ref));
        fix->stats->slots++;
    }
}

static s32 gc_fix_object(void *context, MemoryBlock *mb, size_t size, ImmixObjectKind kind) {
    GcFixup *fix = context;
    Instance *ins = (Instance *) mb;
    if (mb->type == MEM_TYPE_ARR) {
        if (isDataReferByIndex(mb->arr_type_index)) {
            __refer *body = (__refer *) jarray_body(ins);
            s32 length = jarray_length(ins);
            for (s32 i = 0; i < length; ++i) gc_fix_slot(fix, body + i);
        }
    } else {
        JClass *cl = mb->clazz;
        if (cl->gc_ref_count >= 0) {
            c8 *body = instance_fields(ins);
            for (s32 i = 0; i < cl->gc_ref_count; ++i)
                gc_fix_slot(fix, body + cl->gc_ref_offsets[i]);
        } else {
            for (; cl; cl = cl->superclass) {
                for (s32 i = 0; i < cl->fieldPool.field_used; ++i) {
                    FieldInfo *fi = &cl->fieldPool.field[i];
                    if (fi->isrefer && !(fi->access_flags & ACC_STATIC))
                        gc_fix_slot(fix, getInstanceFieldPtr(ins, fi));
                }
            }
        }
    }
    return 0;
}

static void gc_fix_references(void *context, s32 verify) {
    GcFixup *fix = context;
    GcCollector *gc = fix->gc;
    fix->verify = verify;
    // Check roots before overlapping slides can erase forwarding headers.
    if (!verify && gc->move_verify) {
        ArrayList *lists[] = {gc->runtime_refer_copy, gc->side_weakrefs, gc->side_finalizable,
                              gc->side_capturable, gc->immix_pending_finalize, gc->immix_pending_enqueue};
        for (size_t i = 0; i < sizeof(lists) / sizeof(lists[0]); ++i) {
            for (s32 j = 0; j < lists[i]->length; ++j) {
                MemoryBlock *root = lists[i]->data[j];
                if (root && (root->gcflag & GCFLAG_WORD_MASK) == GCWORD_FORWARDED) gc_move_fatal();
            }
        }
    }
    if (immix_visit_objects(gc->immix_heap, gc_fix_object, fix) != IMMIX_OK)
        gc_move_fatal();
    for (s32 i = 0; i < gc->objs_array->length; ++i) {
        MemoryBlock *mb = gc->objs_array->data[i];
        if (mb->type != MEM_TYPE_CLASS || mb->garbage_mark != gc->mark_cnt) continue;
        JClass *cl = (JClass *) mb;
        if (!cl->field_static) continue;
        ArrayList *fields = cl->staticFieldPtrIndex;
        for (s32 j = 0; j < fields->length; ++j)
            gc_fix_slot(fix, getStaticFieldPtr(fields->data[j]));
    }
}

static s64 _gc_immix_collect(GcCollector *collector, s64 *out_mem_total, s64 *out_mem_free,
                             Utf8String **out_threads_dump, s64 *stw_start_ns,
                             s64 *out_stw_spent_ms, ImmixCollectionReason trigger) {
    MiniJVM *jvm = collector->jvm;
    ImmixHeap *heap = (ImmixHeap *) collector->immix_heap;
    ImmixStats stats_before, stats_after;
    ImmixMoveStats move = {0};
    const char *blocker = "off";
    s32 requested = 0, loader_grace = 0;
    ImmixSweepOps sweep_ops;
    ImmixCollectionReason reason = trigger;
    ImmixCollectionReason report_reason = reason;
    size_t report_requested_bytes = 0;
    ImmixPendingData pending;
    ImmixResult immix_rc;
    s64 del = 0;
    s32 pause_result;
    s64 class_total = 0, class_free = 0, class_count = 0, class_del = 0;
#if _JVM_DEBUG_LOG_LEVEL > 1
    s64 t_pause_ns = 0, t_begin_ns = 0, t_mark_ns = 0, t_threaddump_ns = 0;
    s64 t_finalize_ns = 0, t_capture_ns = 0, t_sweep_ns_pre = 0;
    s64 t_class_ns = 0, t_resume_ns = 0;
#endif
    s64 start_ms = currentTimeMillis();
    u32 i, len;

    *out_threads_dump = NULL;
    *out_mem_total = 0;
    *out_mem_free = 0;

    spin_lock(&collector->lock);
    if (collector->gc_request) {
        reason = collector->gc_request_reason;
        requested = 1;
    }
    spin_unlock(&collector->lock);

    vm_share_lock(jvm);
    {
        *stw_start_ns = nanoTime();
        pause_result = _gc_pause_the_world(jvm);
        if (pause_result != 0) {
            if (pause_result != GC_PAUSE_CANCELLED_BEFORE_STOP) {
                _gc_resume_the_world(jvm);
            }
            vm_share_unlock(jvm);
            jvm_printf("[WARN] GC canceled - failed to pause the world\n");
            return -1;
        }
        collector->isworldstoped = 1;
#if _JVM_DEBUG_LOG_LEVEL > 1
        t_pause_ns = nanoTime();
#endif

        //merge class registrations from mutator threads (classic list)
        _gc_splice_stage(collector);


        //publish every mutator's bump cursor before any heap inspection
        immix_flush_all_mutators(heap);

        /* Safety net: finish any lazy sweep left over from the previous
         * cycle. Must run BEFORE the epoch increments and before
         * immix_collection_begin clears line marks, so is_live still sees
         * the garbage_mark values produced by that previous cycle. */
        {
            ImmixSweepOps early_ops;
            early_ops.context = collector;
            early_ops.is_live = _gc_immix_is_live;
            early_ops.before_reclaim = _gc_immix_before_reclaim;
            if (immix_sweep_pending_objects(heap, &early_ops) != IMMIX_OK) {
                jvm_printf("[WARN] immix safety-net drain failed - blocks "
                    "stay quarantined for the next cycle\n");
            }
        }

        if (immix_heap_config(heap)->exact_holes == 2 && immix_verify(heap) != IMMIX_OK) {
            jvm_printf("[IMMIX] exact heap verification failed before collection\n");
            abort();
        }

        /* Both snapshots must describe the same STW cycle (taken after the
         * safety-net drain so its refinements land in stats_before, not in
         * this cycle's del/reclaim diffs). */
        immix_get_stats(heap, &stats_before);

        collector->mark_cnt++;
        if (collector->mark_cnt == 0) {
            collector->mark_cnt = 1;
        }
        immix_rc = immix_collection_begin(heap, reason, collector->mark_cnt);
        if (immix_rc != IMMIX_OK) {
            collector->isworldstoped = 0;
            _gc_resume_the_world(jvm);
            vm_share_unlock(jvm);
            jvm_printf("[ERROR] immix collection begin failed: %s\n",
                       immix_result_string(immix_rc));
            return -1;
        }

#if _JVM_DEBUG_LOG_LEVEL > 1
        t_begin_ns = nanoTime();
#endif
        _gc_copy_objs(jvm);
        _gc_big_search(collector); //exact roots; marks objects and covered lines
#if _JVM_DEBUG_LOG_LEVEL > 1
        t_mark_ns = nanoTime();
#endif

        if (collector->dump_flag == 1) {
            collector->dump_flag = 2;
            const char *path = collector->dump_path ? utf8_cstr(collector->dump_path) : NULL;
            collector->dump_rc = hprof_write_heap(collector, path);
            collector->dump_flag = 3;
        }
        *out_threads_dump = _gc_build_thread_dump(collector);
#if _JVM_DEBUG_LOG_LEVEL > 1
        t_threaddump_ns = nanoTime();
#endif

        //finalize / weak-reference decisions (objects survive this sweep)
        pending.collector = collector;
        pending.finalized = 0;
        pending.enqueued = 0;
        pending.failed = 0;
        arraylist_clear(collector->immix_pending_finalize);
        arraylist_clear(collector->immix_pending_enqueue);
        arraylist_clear(collector->immix_pending_runtimes);
        arraylist_clear(collector->immix_pending_loaders);

        /* Finalize/weak decisions from the side lists: O(list) instead of
         * a full-heap enumeration (registration happens at creation). */
        _gc_side_list_scrub(collector, collector->side_finalizable);
        _gc_side_list_scrub(collector, collector->side_weakrefs);
        _gc_side_list_scrub(collector, collector->side_capturable);
        if (collector->_garbage_thread_status == GARBAGE_THREAD_NORMAL) {
            //finalizable: same predicate as the old heap walk
            len = collector->side_finalizable->length;
            for (i = 0; i < len; i++) {
                MemoryBlock *mb = arraylist_get_value(collector->side_finalizable, i);
                if (mb->garbage_mark != collector->mark_cnt &&
                    mb->clazz->finalizeMethod && !GCFLAG_FINALIZED_GET(mb->gcflag)) {
                    if (!arraylist_push_back_unsafe(collector->immix_pending_finalize, mb)) {
                        jvm_fatal_oom("gc-pending-finalize", 0);
                    }
                    GCFLAG_FINALIZED_SET(mb->gcflag);
                    pending.finalized++;
                }
            }
            //weak references: clear dead targets while all mutators are stopped
            len = collector->side_weakrefs->length;
            for (i = 0; i < len; i++) {
                MemoryBlock *mb = arraylist_get_value(collector->side_weakrefs, i);
                if (_gc_clear_weak_target(collector, mb)) {
                    if (!arraylist_push_back_unsafe(collector->immix_pending_enqueue, mb)) {
                        jvm_fatal_oom("gc-pending-weak", 0);
                    }
                    pending.enqueued++;
                }
            }
            // Pending weak references are already marked. Keep finalizers alive.
            len = collector->immix_pending_finalize->length;
            for (i = 0; i < len; i++) {
                _gc_mark_object(collector, arraylist_get_value(collector->immix_pending_finalize, i));
            }
        }

#if _JVM_DEBUG_LOG_LEVEL > 1
        t_finalize_ns = nanoTime();
#endif
        //dead capture from the capturable side list (loaders, never-started
        //threads): pointers extracted while storage is still valid,
        //destruction deferred until after the world resumes
        {
            len = collector->side_capturable->length;
            for (i = 0; i < len; i++) {
                MemoryBlock *mb = arraylist_get_value(collector->side_capturable, i);
                if (mb->garbage_mark == collector->mark_cnt) continue;
                if (mb->type != MEM_TYPE_INS || !mb->clazz) continue;
                if (GCFLAG_JLOADER_GET(mb->gcflag)) {
                    PeerClassLoader *pcl = classLoaders_find_by_instance(collector->jvm, (Instance *) mb);
                    if (pcl && !pcl->in_pending_destroy) {
                        if (hashtable_num_entries(pcl->classes) == 0) {
                            if (!arraylist_push_back_unsafe(collector->immix_pending_loaders, pcl)) {
                                jvm_fatal_oom("gc-pending-native", 0);
                            }
                            pcl->in_pending_destroy = 1;
                            classloaders_remove(collector->jvm, pcl); //unlink now, destroy later
                        } else {
                            /* Its classes are reclaimed below this cycle and
                             * classes_remove() must still find this loader.
                             * Keep only this block alive for one cycle with a
                             * bare mark: _gc_mark_object() would cascade into
                             * the loader's fields and drag the dying classes
                             * (and their statics) back to life, so the table
                             * would never empty and the loader would leak
                             * every cycle.  Next cycle finds the table empty
                             * and takes the destroy path.  The loader's own
                             * immix lines must be marked as well: allocator
                             * liveness is tracked per line, and unmarked
                             * lines would be handed back out while the
                             * object is still alive. */
                            loader_grace = 1;
                            mb->garbage_mark = collector->mark_cnt;
                            if (collector->immix_heap) {
                                immix_collection_mark((ImmixHeap *) collector->immix_heap, mb,
                                                      mb->heap_size > 0
                                                          ? (size_t) mb->heap_size
                                                          : sizeof(MemoryBlock));
                            }
                        }
                    }
                } else if (GCFLAG_JTHREAD_GET(mb->gcflag)) {
                    Runtime *ort = jthread_get_stackframe_value(collector->jvm, (Instance *) mb);
                    if (ort && !ort->in_pending_destroy) {
                        if (!arraylist_push_back_unsafe(collector->immix_pending_runtimes, ort)) {
                            jvm_fatal_oom("gc-pending-native", 0);
                        }
                        ort->in_pending_destroy = 1;
                        jthread_set_stackframe_value(collector->jvm, (Instance *) mb, NULL);
                    }
                }
            }
            //compact all side lists: drop entries about to be reclaimed
            _gc_side_compact(collector, collector->side_finalizable);
            _gc_side_compact(collector, collector->side_weakrefs);
            _gc_side_compact(collector, collector->side_capturable);
        }
#if _JVM_DEBUG_LOG_LEVEL > 1
        t_capture_ns = nanoTime();
#endif

#if _JVM_DEBUG_LOG_LEVEL > 1
        t_sweep_ns_pre = nanoTime();
#endif
        /* Reclaim Java objects before their JClass metadata.  Header
         * validation and instance destruction may dereference mb->clazz. */
        sweep_ops.context = collector;
        sweep_ops.is_live = _gc_immix_is_live;
        sweep_ops.before_reclaim = _gc_immix_before_reclaim;
        immix_rc = immix_collection_sweep(heap, &sweep_ops);
        if (immix_rc == IMMIX_OK && collector->move_enabled) {
            blocker = gc_move_blocker(collector);
            /* A bare-marked dying loader has untraced fields. Never
             * inspect them. Amortize the full fixup across debt cycles. */
            if (!blocker && loader_grace) blocker = "loader";
            if (!blocker && !requested && !collector->move_verify &&
                (stats_before.collection_count + 1) % 4) blocker = "interval";
            if (!blocker) {
                GcFixup fix = {collector, &move, 0};
                immix_rc = immix_sweep_pending_objects(heap, &sweep_ops);
                if (immix_rc == IMMIX_OK) {
                    gc_pin_roots(collector);
                    immix_evacuate(heap, &move, gc_fix_references, &fix, collector->move_verify);
                    if (collector->move_verify && immix_verify(heap) != IMMIX_OK) gc_move_fatal();
                }
            }
        }
        if (immix_rc == IMMIX_OK) {
            immix_rc = immix_collection_end(heap);
        } else {
            immix_collection_abort(heap);
        }
        if (immix_rc != IMMIX_OK) {
            immix_collection_abort(heap);
            collector->isworldstoped = 0;
            _gc_resume_the_world(jvm);
            vm_share_unlock(jvm);
            jvm_printf("[ERROR] immix collection sweep/end failed: %s\n",
                       immix_result_string(immix_rc));
            return -1;
        }

        //classes (and any classic-list object) reclamation
        {
#if _JVM_DEBUG_LOG_LEVEL > 1
            t_class_ns = nanoTime();
#endif
            ArrayList *list = collector->objs_array;
            s32 ci, cw = 0;
            for (ci = 0; ci < list->length; ci++) {
                MemoryBlock *curmb = (MemoryBlock *) list->data[ci];
                s32 size = curmb->heap_size;
                if (curmb->garbage_mark != collector->mark_cnt) {
                    if (curmb->type == MEM_TYPE_CLASS) {
                        classes_remove(jvm, (JClass *) curmb);
                    } else if (GCFLAG_JLOADER_GET(curmb->gcflag)) {
                        PeerClassLoader *pcl = classLoaders_find_by_instance(jvm, (Instance *) curmb);
                        if (pcl) {
                            classloaders_remove(jvm, pcl);
                            classloader_destroy(pcl);
                        }
                    } else if (GCFLAG_JTHREAD_GET(curmb->gcflag)) {
                        Runtime *ort = jthread_get_stackframe_value(jvm, (Instance *) curmb);
                        jthread_run_finalize(ort);
                    }
                    memoryblock_destroy(curmb);
                    class_free += size;
                    class_del++;
                } else {
                    list->data[cw++] = curmb;
                    class_total += size;
                    class_count++;
                }
            }
            while (list->length > cw) {
                arraylist_pop_back_unsafe(list);
            }
        }

        _gc_consume_request(collector, &report_reason, &report_requested_bytes);
        collector->isworldstoped = 0;
#if _JVM_DEBUG_LOG_LEVEL > 1
        t_resume_ns = nanoTime();
#endif
        _gc_resume_the_world(jvm);
        {
            s64 stw_spent_ns = nanoTime() - *stw_start_ns;
            if (stw_spent_ns > 0) {
                ATOMIC_ADD64(&collector->stw_total_ns, stw_spent_ns);
            }
            *out_stw_spent_ms = stw_spent_ns / 1000000;
        }
    }
    vm_share_unlock(jvm);

    /* Lazy sweep completion (world running): clear deferred dead-object
     * start bits and release quarantined blocks back to the allocator.
     * This MUST finish before the completed-cycle signal: allocation slow
     * paths retry exactly once after waking, and reclaimed blocks are only
     * acquirable once the drain has classified them. */
    if (immix_sweep_pending_objects(heap, &sweep_ops) != IMMIX_OK) {
        jvm_printf("[WARN] immix lazy sweep drain failed - dead starts may "
            "remain set; quarantined blocks retained\n");
    }

    /* Post-drain snapshot: pending blocks contributed line-granular estimates
     * during STW; the drain walks every object anyway, so taking the stats
     * here turns those estimates into exact counts at zero extra cost. */
    immix_get_stats(heap, &stats_after);

    if (collector->move_trace) {
        if (immix_heap_config(heap)->exact_holes) {
            jvm_printf("[IMMIX-EXACT] cycle=%llu reused_bytes=%llu subline_bytes=%llu\n",
                       (unsigned long long) stats_after.collection_count,
                       (unsigned long long) stats_after.exact_reused_bytes,
                       (unsigned long long) stats_after.exact_subline_bytes);
        }
        jvm_printf("[IMMIX-MOVE] cycle=%llu skip=%s candidates=%u pinned=%u roots=%u addresses=%u monitors=%u hashes=%u sources=%u targets=%u holes=%u objects=%llu bytes=%llu slots=%llu live=%llu committed=%llu stw_ms=%lld compacted=%u slid_objs=%u slid_bytes=%llu compact_skipped=%u net_free_block_bytes=%llu pin_entries=%u pin_refs=%u\n",
                   stats_after.collection_count, blocker ? blocker : "none",
                   move.candidates, move.pinned, move.pinned_roots, move.pinned_addresses,
                   move.pinned_monitors, move.hashes, move.sources, move.targets, move.holes,
                   move.objects, move.bytes, move.slots, stats_after.live_bytes,
                   stats_after.committed_bytes, *out_stw_spent_ms, move.compacted,
                   move.slid_objects, move.slid_bytes, move.compact_skipped, move.net_free_block_bytes,
                   collector->snapshot_pin_entries, collector->snapshot_pin_refs);
    }
    immix_adjust_after_gc(heap, &stats_after, report_reason, report_requested_bytes);

    /* Return fully-free blocks to the OS when committed runs far past the
     * live set: trigger at 2x live, trim toward 1.5x live, at most once per
     * 30s.  Runs with the world running, after the lazy drain so pending
     * blocks are classifiable; trimmed blocks stay in the free list and are
     * recommitted on demand.  Trim only reaches whole-empty blocks, so the
     * target is a floor, not an exact value. */
    if (collector->immix_heap && stats_after.live_bytes > 0 &&
        stats_after.committed_bytes > stats_after.live_bytes * 2) {
        s64 now_ms = currentTimeMillis();
        if (now_ms - collector->trim_last_ms > 30000) {
            size_t trim_target = (size_t) (stats_after.live_bytes +
                                           stats_after.live_bytes / 2);
            if (immix_trim(heap, trim_target) == IMMIX_OK) {
                ImmixStats trimmed;
                collector->trim_last_ms = now_ms;
                immix_get_stats(heap, &trimmed);
                jvm_printf("[INFO]immix trim: live=%llu committed=%llu -> %llu\n",
                           (unsigned long long) stats_after.live_bytes,
                           (unsigned long long) stats_after.committed_bytes,
                           (unsigned long long) trimmed.committed_bytes);
            }
        }
    }

    /* Wake allocation waiters only now: the heap is published and the soft
     * limit already reflects this cycle. Slow Java finalizers below still
     * run after the signal and cannot delay allocation. */
    _gc_signal_completed_cycle(collector);

    //deferred Java-level execution and native destruction, world running
    if (collector->_garbage_thread_status == GARBAGE_THREAD_NORMAL) {
        len = collector->immix_pending_finalize->length;
        for (i = 0; i < len; i++) {
            instance_finalize((Instance *) arraylist_get_value(collector->immix_pending_finalize, i),
                              collector->runtime);
        }
        len = collector->immix_pending_enqueue->length;
        for (i = 0; i < len; i++) {
            instance_of_reference_enqueue((Instance *) arraylist_get_value(collector->immix_pending_enqueue, i),
                                          collector->runtime);
        }
        arraylist_clear(collector->immix_pending_finalize);
        arraylist_clear(collector->immix_pending_enqueue);
    } else if (collector->_garbage_thread_status == GARBAGE_THREAD_STOP) {
        //shutting down: no more Java code may run, but natives must be freed
        arraylist_clear(collector->immix_pending_finalize);
        arraylist_clear(collector->immix_pending_enqueue);
    }
    {
        len = collector->immix_pending_runtimes->length;
        for (i = 0; i < len; i++) {
            Runtime *ort = (Runtime *) arraylist_get_value(collector->immix_pending_runtimes, i);
            ort->in_pending_destroy = 0;
            threadlist_remove(ort);
            if (collector->jvm->jdwp_enable && jdwp_client_count(collector->jvm->jdwpserver)) {
                //instance storage is gone; JDWP treats the stale id as collected
                event_on_thread_death(collector->jvm->jdwpserver, ort->thrd_info->jthread);
            }
            runtime_destroy(ort);
        }
        len = collector->immix_pending_loaders->length;
        for (i = 0; i < len; i++) {
            PeerClassLoader *pcl = (PeerClassLoader *) arraylist_get_value(collector->immix_pending_loaders, i);
            pcl->in_pending_destroy = 0;
            classloader_destroy(pcl);
        }
        arraylist_clear(collector->immix_pending_runtimes);
        arraylist_clear(collector->immix_pending_loaders);
    }

#if _JVM_DEBUG_LOG_LEVEL > 1
    jvm_printf("[INFO]immix stw ms: pause=%.2f begin=%.2f mark=%.2f threaddump=%.2f finalize=%.2f capture=%.2f sweep=%.2f class=%.2f total=%.2f\n",
               (t_pause_ns - *stw_start_ns) / 1000000.0,
               (t_begin_ns - t_pause_ns) / 1000000.0,
               (t_mark_ns - t_begin_ns) / 1000000.0,
               (t_threaddump_ns - t_mark_ns) / 1000000.0,
               (t_finalize_ns - t_threaddump_ns) / 1000000.0,
               (t_capture_ns - t_finalize_ns) / 1000000.0,
               (t_sweep_ns_pre - t_capture_ns) / 1000000.0,
               (t_class_ns - t_sweep_ns_pre) / 1000000.0,
               (t_resume_ns - *stw_start_ns) / 1000000.0);
#endif

    del = (s64) (stats_after.reclaimed_object_count - stats_before.reclaimed_object_count)
          + class_del;

    spin_lock(&collector->lock);
    collector->obj_count = (s64) stats_after.live_object_count + class_count;
    collector->obj_heap_size = (s64) stats_after.live_bytes + class_total;
    spin_unlock(&collector->lock);

#if _JVM_DEBUG_LOG_LEVEL > 1
    spin_lock(&collector->lock);
    u64 accepted = collector->explicit_accepted, ignored = collector->explicit_ignored;
    spin_unlock(&collector->lock);
    jvm_printf("[INFO]immix gc: reason=%d del=%lld live=%llu objs=%llu committed=%llu blocks(f=%u,r=%u,full=%u) chunks=%u stw=%lldms drain+fin=%.0fms pending(f=%d,w=%d) moved_objs=%llu net_free_block_bytes=%llu move_skip=%s compacted=%u slid_objs=%u slid_bytes=%llu compact_skipped=%u pin_entries=%u pin_refs=%u trigger=%s explicit_requests=%llu explicit_accepted=%llu explicit_ignored=%llu exact_reused_total=%llu subline_total=%llu\n",
               report_reason, del,
               (unsigned long long) stats_after.live_bytes,
               (unsigned long long) stats_after.live_object_count,
               (unsigned long long) stats_after.committed_bytes,
               stats_after.free_block_count, stats_after.recyclable_block_count,
               stats_after.full_block_count, stats_after.chunk_count,
               *out_stw_spent_ms,
               (double) (currentTimeMillis() - start_ms) - (double) *out_stw_spent_ms,
               pending.finalized, pending.enqueued,
               (unsigned long long) move.objects,
               (unsigned long long) move.net_free_block_bytes,
               blocker ? blocker : "none", move.compacted, move.slid_objects,
               (unsigned long long) move.slid_bytes, move.compact_skipped,
               collector->snapshot_pin_entries, collector->snapshot_pin_refs, gc_trigger_name(trigger),
               (unsigned long long)(accepted + ignored), (unsigned long long)accepted, (unsigned long long)ignored,
               (unsigned long long) stats_after.exact_reused_bytes,
               (unsigned long long) stats_after.exact_subline_bytes);
#endif

    *out_mem_total = (s64) stats_before.live_bytes + class_total + class_free;
    *out_mem_free = (s64) (stats_after.reclaimed_bytes - stats_before.reclaimed_bytes)
                    + class_free;
    return del;
}

/**
 * Executes a full garbage collection cycle.
 *
 * @param collector A pointer to the GcCollector instance that manages garbage collection for the JVM.
 * @return The number of objects deleted during this GC cycle.

 * This function performs a complete garbage collection process, including:
 * 1. Initiates garbage collection by setting the `isgc` flag and recording the start time.
 * 2. Pauses the world by stopping all threads and preparing resources for GC using `_gc_pause_the_world`.
   *   If pausing fails, resumes the world and returns -1.
 * 3. Merges temporary object lists into the main list and copies references from runtime stacks.
 * 4. Begins the mark phase with `_gc_big_search`, incrementing the mark counter and marking reachable objects.
 * 5. Processes finalize methods for eligible objects and enqueues weak references for objects no longer reachable.
   *   Re-marks these objects for collection on the next cycle.
 * 6. Clears unreachable objects, updates total memory usage stats, and destroys them.
 * 7. Updates the count of live objects and heap size after clearing dead objects.
 * 8. Logs performance metrics related to GC timing.
 * 9. Resumes the world and unlocks shared resources.
 * 10. Optionally calls `jvm_squeeze` if MEM_ALLOC_LTALLOC is defined.
 * 11. Resets the `isgc` flag and returns the number of deleted objects.
 */

static s64 _garbage_collect(GcCollector *collector, ImmixCollectionReason trigger) {
    ImmixCollectionReason classic_reason = IMMIX_GC_EXPLICIT;
    size_t classic_requested = 0;
    collector->isgc = 1;
    s64 mem_total = 0, mem_free = 0;
    s64 del = 0;
    s64 time, start;
    s64 stw_start_ns = 0;
    s64 immix_stw_ms = 0;
    s32 pause_result;
    Utf8String *threads_dump = NULL;
    MiniJVM *jvm = collector->jvm;

    start = time = currentTimeMillis();

    if (collector->immix_heap) {
        del = _gc_immix_collect(collector, &mem_total, &mem_free, &threads_dump,
                                &stw_start_ns, &immix_stw_ms, trigger);
        if (del < 0) {
            collector->isgc = 0;
            return del;
        }
    } else {
        //prepar gc resource ,
        vm_share_lock(jvm);
        {
            stw_start_ns = nanoTime();
            pause_result = _gc_pause_the_world(jvm);
            if (pause_result != 0) {
                if (pause_result != GC_PAUSE_CANCELLED_BEFORE_STOP) {
                    _gc_resume_the_world(jvm);
                }
                vm_share_unlock(jvm);
                jvm_printf("[WARN] GC canceled - failed to pause the world\n");
                collector->isgc = 0;
                return -1;
            }
            collector->isworldstoped = 1;
            _gc_splice_stage(collector);
#if _JVM_DEBUG_GARBAGE
            jvm_printf("garbage_move_cache %lld\n", (currentTimeMillis() - time));
            time = currentTimeMillis();
#endif

#if _JVM_DEBUG_GARBAGE
            jvm_printf("garbage_move_cache %lld\n", (currentTimeMillis() - time));
            time = currentTimeMillis();
#endif
            _gc_copy_objs(jvm);
            //
#if _JVM_DEBUG_GARBAGE
            jvm_printf("garbage_copy_refer %lld\n", (currentTimeMillis() - time));
            time = currentTimeMillis();
#endif
            //real GC start
            //
            collector->mark_cnt++;
            if (collector->mark_cnt == 0) {
                collector->mark_cnt = 1;
            }
            _gc_big_search(collector);
            //
            if (collector->dump_flag == 1) {
                collector->dump_flag = 2;
                const char *path = collector->dump_path ? utf8_cstr(collector->dump_path) : NULL;
                collector->dump_rc = hprof_write_heap(collector, path);
                collector->dump_flag = 3;
            }
            threads_dump = _gc_build_thread_dump(collector);

            /* Keep-alive pushes below are checked and fatal on failure; the
             * queue keeps its capacity across cycles (clear never shrinks),
             * so no pre-counting walk of the object list is needed. */
#if _JVM_DEBUG_GARBAGE
            jvm_printf("garbage_big_search %lld\n", (currentTimeMillis() - time));
            time = currentTimeMillis();
#endif

#if _JVM_DEBUG_GARBAGE_DUMP > 0
            _gc_print_obj_list(collector);
#endif

            _gc_consume_request(collector, &classic_reason, &classic_requested);
            collector->isworldstoped = 0;
            _gc_resume_the_world(jvm);
            if (stw_start_ns > 0) {
                s64 stw_spent_ns = nanoTime() - stw_start_ns;
                if (stw_spent_ns > 0) {
                    ATOMIC_ADD64(&collector->stw_total_ns, stw_spent_ns);
                }
                immix_stw_ms = stw_spent_ns / 1000000; /* true pause window */
            }
        }
        vm_share_unlock(jvm);

#if _JVM_DEBUG_GARBAGE
        jvm_printf("garbage_resume_the_world %lld\n", (currentTimeMillis() - time));
#endif

        //finalize
        // Finalizable objects must survive the sweep below.
        arraylist_clear(collector->classic_pending);

        ArrayList *objs = collector->objs_array;
        u32 fi;
        //finalize
        if (collector->_garbage_thread_status == GARBAGE_THREAD_NORMAL) {
            for (fi = 0; fi < (u32) objs->length; fi++) {
                MemoryBlock *curmb = (MemoryBlock *) objs->data[fi];
                if (curmb->type == MEM_TYPE_INS) {
                    s32 keep_alive = 0;
                    //execute finalize() method
                    if (curmb->clazz->finalizeMethod) {
                        // there is a method called finalize
                        if (curmb->garbage_mark != collector->mark_cnt && !GCFLAG_FINALIZED_GET(curmb->gcflag)) {
                            instance_finalize((Instance *) curmb, collector->runtime);
                            GCFLAG_FINALIZED_SET(curmb->gcflag);
                            keep_alive = 1;
                        }
                    }
                    if (GCFLAG_WEAKREFERENCE_GET(curmb->gcflag) &&
                        _gc_clear_weak_target(collector, curmb)) {
                        instance_of_reference_enqueue((Instance *) curmb, collector->runtime);
                    }
                    if (keep_alive &&
                        !arraylist_push_back_unsafe(collector->classic_pending, curmb)) {
                        jvm_fatal_oom("gc-classic-pending-invariant",
                                      sizeof(ArrayListValue));
                    }
                }
            }

            //remark this obj
            {
                u32 i, len = collector->classic_pending->length;
                for (i = 0; i < len; i++) {
                    _gc_mark_object(collector, arraylist_get_value(collector->classic_pending, i));
                }
            }
        }

#if _JVM_DEBUG_GARBAGE
        jvm_printf("garbage_finalize %lld\n", (currentTimeMillis() - time));
        time = currentTimeMillis();
#endif
        //clear
        s32 cw = 0;
        s64 iter = 0;
        s32 si;
        for (si = 0; si < objs->length; si++) {
            iter++;
            MemoryBlock *curmb = (MemoryBlock *) objs->data[si];
            s32 size = curmb->heap_size;
            mem_total += size;
            if (curmb->garbage_mark != collector->mark_cnt) {
                mem_free += size;
                //
#if _JVM_DEBUG_GARBAGE_DUMP > 1
                Utf8String *sus = utf8_create();
                _gc_get_obj_name(collector, curmb, sus);
                jvm_printf("X: %s[%llx]\n", utf8_cstr(sus), (s64) (intptr_t) curmb);
                utf8_destroy(sus);
#endif
                if (curmb->type == MEM_TYPE_CLASS) {
                    classes_remove(collector->jvm, (JClass *) curmb);
                } else if (GCFLAG_JLOADER_GET(curmb->gcflag)) {
                    // curmb->class might be destroyed, when gc_destroy() called
#if _JVM_DEBUG_GARBAGE_DUMP > 1
                    jvm_printf("X: [%llx] classloader\n", (s64) (intptr_t) curmb);
#endif
                    PeerClassLoader *pcl = classLoaders_find_by_instance(jvm, (Instance *) curmb);
#if _JVM_DEBUG_LOG_LEVEL > 1
                    jvm_printf("[INFO] [%llx] classloader destroied class:%s\n", (s64) (intptr_t) curmb, utf8_cstr(pcl->jloader->mb.clazz->name));
#endif
                    if (pcl) {
                        classloaders_remove(jvm, pcl);
                        classloader_destroy(pcl);
                    }
                } else if (GCFLAG_JTHREAD_GET(curmb->gcflag)) {
                    //process thread if it created but not started
                    Runtime *ort = jthread_get_stackframe_value(jvm, (Instance *) curmb);
                    jthread_run_finalize(ort);
                }
                memoryblock_destroy(curmb);
                del++;
            } else {
                objs->data[cw++] = curmb;
            }
        }
        while (objs->length > cw) {
            arraylist_pop_back_unsafe(objs);
        }
        arraylist_clear(collector->classic_pending);
        spin_lock(&collector->lock);
        collector->obj_count = iter - del;
        collector->obj_heap_size -= mem_free;
        spin_unlock(&collector->lock);
    }

    /* Both backends resume inside their collect block; the remainder of
     * this function (classic sweep, lazy drain, finalizers, history) runs
     * with the world live and must not be charged to the pause. */
    s64 time_stopWorld = immix_stw_ms;
    time = currentTimeMillis();
    //

#if __JVM_PRI_ALLOC__
    mi_collect(true);
    if (!collector->immix_heap) {
        _gc_malloc_adjust_soft_limit(collector, classic_reason, classic_requested);
    }
#endif
    if (!collector->immix_heap) {
        _gc_signal_completed_cycle(collector);
    }
    s64 time_gc = currentTimeMillis() - time;
    s64 obj_total = collector->obj_count + del;
#if _JVM_DEBUG_LOG_LEVEL > 1
    jvm_printf("[INFO]gc obj: %lld->%lld   heap: %lld -> %lld  jitcode: %lld  stop_world: %lld  gc:%lld\n",
               obj_total, collector->obj_count,
               mem_total, collector->obj_heap_size,
               collector->jit_heap_size, time_stopWorld, time_gc);
#if __JVM_PRI_ALLOC__
    pri_alloc_print_debug_info();
#endif
#endif
    //push msg to java
    if (get_jvm_state(jvm) != JVM_STATUS_STOPED) {
        // the _gc_push_history_to_java() will new instance , so the gc can't stop forever
        _gc_push_history_to_java(collector, obj_total, mem_total, time_stopWorld, time_gc, threads_dump);
    }
    if (threads_dump) {
        utf8_destroy(threads_dump);
    }

#ifdef MEM_ALLOC_LTALLOC
    jvm_squeeze(0);
#endif
    collector->isgc = 0;
    return del;
}


/**
 * Each thread marks the objects it still needs to use, indicating they cannot be collected.
 */
static void _list_iter_thread_pause(ArrayListValue value, void *para) {
#if _JVM_DEBUG_LOG_LEVEL > 1
    //print_runtime_stack((Runtime *) value);
#endif
    jthread_suspend((Runtime *) value);
}

/**
 * count paused thread
 * @param value
 * @param para
 */
static void _list_iter_thread_check_pause(ArrayListValue value, void *para) {
    Runtime *runtime = (Runtime *) value;
    if (runtime->thrd_info->thread_status == THREAD_STATUS_NEW || runtime->thrd_info->thread_status == THREAD_STATUS_ZOMBIE) {
        return;
    }
    if (runtime->thrd_info->is_suspend || /// While executing bytecode, if suspend_count is not 0, pause bytecode execution and set is_suspend = 1
        runtime->thrd_info->is_blocking) {
        // During certain IO waits, JNI sets is_blocking = 1
        return;
    }
    s32 *all_thread_paused = (s32 *) para;
    *all_thread_paused = 0; //mark this thread is not suspend
    vm_share_notifyall(runtime->jvm);
}

static void _list_iter_thread_move_objs_2_gc(ArrayListValue value, void *para) {
    Runtime *runtime = (Runtime *) value;
    gc_move_objs_thread_2_gc(runtime);
}

s32 _gc_pause_the_world(MiniJVM *jvm) {
    GcCollector *collector = jvm->collector;
    ArrayList *thread_list = jvm->thread_list;
    s32 i;
    //jvm_printf("thread size:%d\n", thread_list->length);
    /* Java loader callbacks are ordinary mutators. Their classes and
     * loaders are rooted, so overlapping callbacks need not drain first. */
    // System.exit cancels background cycles while mutators unwind with
    // no_pause set. gc_destroy still needs synchronous collection after
    // the worker and Java threads have stopped. Preserve the exit status.
    const s32 teardown = collector->_garbage_thread_status == GARBAGE_THREAD_DEAD;
    if (!teardown && collector->exit_flag) return GC_PAUSE_CANCELLED_BEFORE_STOP;
    jvm->gc_class_gate = 1;
    arraylist_iter_safe(thread_list, _list_iter_thread_pause, NULL);

    s32 all_thread_paused = 1;
    while (1) {
        all_thread_paused = 1;
        arraylist_iter_safe(thread_list, _list_iter_thread_check_pause, &all_thread_paused);
        if (all_thread_paused) {
            break;
        }
        //Release vm_share while waiting: mutators need it to publish
        //is_suspend and notify us. Spinning with it held prevents progress.
        vm_share_timedwait(jvm, 20);
        /* System.exit() marked every thread no_pause=1 (thread_stop_all);
         * they will NEVER park, and this loop has no other exit - the GC
         * would hang the whole process. Abandon the cycle instead: the
         * caller unwinds and re-arms. */
        if (!teardown && collector->exit_flag) {
            return -1;
        }
    }

    arraylist_iter_safe(thread_list, _list_iter_thread_move_objs_2_gc, NULL);
    //此处可能存在多线程交互，比如某个线程结束等情况，导致for错误，crush
    //         spin_lock(&thread_list->spinlock);
    //         {
    //             for (i = 0; i < thread_list->length; i++) {
    //                 Runtime *runtime = arraylist_get_value(thread_list, i);
    //                 if (_gc_wait_thread_suspend(jvm, runtime) == -1) {
    //                     return -1;
    //                 }
    //                 gc_move_objs_thread_2_gc(runtime);
    //
    // #if _JVM_DEBUG_GARBAGE_DUMP > 1
    //                 Utf8String *stack = utf8_create();
    //                 getRuntimeStack(runtime, stack);
    //                 jvm_printf("%s\n", utf8_cstr(stack));
    //                 utf8_destroy(stack);
    // #endif
    //             }
    //         }
    //         spin_unlock(&thread_list->spinlock);
    gc_move_objs_thread_2_gc(collector->runtime); // maybe someone new object in finalize...

    return 0;
}

s32 _gc_resume_the_world(MiniJVM *jvm) {
    GcCollector *collector = jvm->collector;
    ArrayList *thread_list = jvm->thread_list;
    s32 i;
    /* Every caller resumes while holding vm_share_lock(). Clear the class
     * gate before broadcasting so parked class operations can continue after
     * the world has resumed. */
    jvm->gc_class_gate = 0;
    vm_share_notifyall(jvm);
    for (i = 0; i < thread_list->length; i++) {
        Runtime *runtime = arraylist_get_value(thread_list, i);
        if (runtime) {
#if _JVM_DEBUG_GARBAGE_DUMP > 1
            Utf8String *stack = utf8_create();
            getRuntimeStack(runtime, stack);
            jvm_printf("%s\n", utf8_cstr(stack));
            utf8_destroy(stack);
#endif
            jthread_resume(runtime);
            vm_share_notifyall(jvm);
        }
    }

    return 0;
}


s32 _gc_wait_thread_suspend(MiniJVM *jvm, Runtime *runtime) {
    if (runtime->thrd_info->thread_status == THREAD_STATUS_NEW || runtime->thrd_info->thread_status == THREAD_STATUS_ZOMBIE) {
        return 0;
    }
    while (!(runtime->thrd_info->is_suspend || /// While executing bytecode, if suspend_count is not 0, pause bytecode execution and set is_suspend = 1
             runtime->thrd_info->is_blocking) // During certain IO waits, JNI sets is_blocking = 1
    ) {
        //
        vm_share_notifyall(jvm);
        vm_share_timedwait(jvm, 100);
        if (jvm->collector->_garbage_thread_status != GARBAGE_THREAD_NORMAL) {
            return -1;
        }
    }
    return 0;
}

//=================================  big_search ==================================

/* Count and copy the same monitor roots once per thread, even when
 * there are no JNI temporary roots. The world is stopped for both passes. */
static size_t _gc_monitor_roots(JavaThreadInfo *thread, ArrayList *roots) {
    size_t count = 0;
    for (ThreadLock *lock = thread->owned_lock_head; lock; lock = lock->owner_next) {
        if (roots) arraylist_push_back_unsafe(roots, lock->object);
        count++;
    }
    if (thread->waiting_lock) {
        if (roots) arraylist_push_back_unsafe(roots, thread->waiting_lock->object);
        count++;
    }
    if (thread->entering_lock) {
        if (roots) arraylist_push_back_unsafe(roots, thread->entering_lock->object);
        count++;
    }
    return count;
}

static s32 _gc_count_thread_roots(Runtime *runtime, size_t *count) {
    s32 i, imax;
    RuntimeStack *stack;
    GcTempRootTable *temp_roots;

    if (!runtime || !runtime->thrd_info || !runtime->stack || !count) return -1;
    if (*count == SIZE_MAX) return -1;
    (*count)++; /* JavaThreadInfo.jthread, including a NULL slot */
    if (runtime->thrd_info->context_classloader) (*count)++;
    stack = runtime->stack;
    for (i = 0, imax = stack_size(stack); i < imax; i++) {
        if (stack->store[i].rvalue) {
            if (*count == SIZE_MAX) return -1;
            (*count)++;
        }
    }
    temp_roots = &runtime->thrd_info->temp_roots;
    if (temp_roots->count < 0 || (size_t) temp_roots->count > SIZE_MAX - *count) return -1;
    *count += (size_t) temp_roots->count;
    size_t monitors = _gc_monitor_roots(runtime->thrd_info, NULL);
    if (monitors > SIZE_MAX - *count) return -1;
    *count += monitors;
    return 0;
}

void _gc_copy_objs(MiniJVM *jvm) {
    size_t root_count = 0;
    Runtime *jdwp_runtime = NULL;
    s32 i;

    /* Reserve the whole snapshot before writing the first root.  A partial
     * root set must never reach mark/sweep. */
    for (i = 0; i < jvm->thread_list->length; i++) {
        Runtime *runtime = threadlist_get(jvm, i);
        if (runtime->thrd_info->thread_status != THREAD_STATUS_ZOMBIE &&
            _gc_count_thread_roots(runtime, &root_count) != 0) {
            size_t requested = root_count > SIZE_MAX / sizeof(ArrayListValue)
                                   ? SIZE_MAX
                                   : root_count * sizeof(ArrayListValue);
            jvm_fatal_oom("gc-root-snapshot-count", requested);
        }
    }
    if (jvm->jdwp_enable && jvm->jdwpserver) {
        jdwp_runtime = jdwp_get_runtime(jvm->jdwpserver);
        if (jdwp_runtime && _gc_count_thread_roots(jdwp_runtime, &root_count) != 0) {
            size_t requested = root_count > SIZE_MAX / sizeof(ArrayListValue)
                                   ? SIZE_MAX
                                   : root_count * sizeof(ArrayListValue);
            jvm_fatal_oom("gc-root-snapshot-count", requested);
        }
    }
    /* One STW snapshot drives both marking and Immix block exclusion.
     * Never iterate mutable pin entries during evacuation or verification. */
    GcCollector *gc = jvm->collector;
    spin_lock(&gc->pin_lock);
    gc->snapshot_pin_entries = gc->pin_entries;
    gc->snapshot_pin_refs = gc->pin_refs;
    if (root_count > INT32_MAX || gc->pin_entries > INT32_MAX - root_count ||
        !arraylist_ensure_capacity_unsafe(gc->runtime_refer_copy,
                                         (s32) (root_count + gc->pin_entries))) {
        spin_unlock(&gc->pin_lock);
        size_t requested = root_count > SIZE_MAX / sizeof(ArrayListValue)
                               ? SIZE_MAX
                               : root_count * sizeof(ArrayListValue);
        jvm_fatal_oom("gc-root-snapshot", requested);
    }
    arraylist_clear(gc->runtime_refer_copy);
    if (gc->pin_entries) {
        for (u32 b = 0; b < GC_PIN_BUCKETS; ++b) {
            for (GcPin *p = gc->pins[b]; p; p = p->next)
                arraylist_push_back_unsafe(gc->runtime_refer_copy, p->owner);
        }
    }
    spin_unlock(&gc->pin_lock);
    //jvm_printf("thread set size:%d\n", thread_list->length);
    for (i = 0; i < jvm->thread_list->length; i++) {
        Runtime *runtime = threadlist_get(jvm, i);
        if (runtime->thrd_info->thread_status != THREAD_STATUS_ZOMBIE) {
            //zombie thread is not need to mark
            _gc_copy_objs_from_thread(runtime);
        } else {
            s32 debug = 1;
        }
    }
    //    arraylist_iter_safe(thread_list, _list_iter_iter_copy, NULL);
    // Debug thread
    if (jdwp_runtime) {
        _gc_copy_objs_from_thread(jdwp_runtime);
    }
}

/**
 * Copies object references from a thread's runtime stack and temporary holder for garbage collection.
 *
 * @param pruntime A pointer to the Runtime instance representing the current thread.
 * @return 0 on successful completion.

 * This function performs the following actions:
 * 1. Retrieves the GcCollector instance associated with the JVM.
 * 2. Adds the thread's JavaThreadInfo (`pruntime->thrd_info->jthread`) to the collector's runtime reference copy list (`collector->runtime_refer_copy`).
 * 3. Resets the free stack space by marking the current stack pointer as the clean point, and clears unused stack entries.
 * 4. Iterates over the stack of the given thread's Runtime and adds each non-null reference value found in the StackEntry to the reference copy list.
 * 5. Adds every entry of the thread's temporary root table to the reference copy list.
 * 6. Upon completion, it signals that the references have been copied and are ready for garbage collection.
 */

s32 _gc_copy_objs_from_thread(Runtime *pruntime) {
    GcCollector *collector = pruntime->jvm->collector;
    arraylist_push_back_unsafe(collector->runtime_refer_copy, pruntime->thrd_info->jthread);
    if (pruntime->thrd_info->thread_status != THREAD_STATUS_ZOMBIE) {
    }
    //a live thread's context classloader is a strong reference (JVM semantics);
    //unscanned it would dangle after the loader unloads
    if (pruntime->thrd_info->context_classloader) {
        arraylist_push_back_unsafe(collector->runtime_refer_copy,
                                   pruntime->thrd_info->context_classloader);
    }

    Runtime *runtime = pruntime;
    RuntimeStack *stack = runtime->stack;

    //    jvm_printf("stack:%llx:", (s64) (intptr_t) stack);
    //    s32 j;
    //    for (j = stack_size(stack); j < stack->max_size; j++) {
    //        if ((stack->store + j)->rvalue) {
    //            jvm_printf("%d->%llx,", j, (s64) (intptr_t) (stack->store + j)->rvalue);
    //        }
    //    }
    //    jvm_printf("\n");

    //reset free stack space
    stack->gc_clean = stack->sp;
    memset(stack->sp, 0, sizeof(StackEntry) * (stack->max_size - stack_size(stack)));

    s32 i, imax;
    StackEntry *entry;
    for (i = 0, imax = stack_size(stack); i < imax; i++) {
        entry = stack->store + i;
        if (entry->rvalue) {
            MemoryBlock *mb = (MemoryBlock *) entry->rvalue;
            if (mb->clazz && strstr(utf8_cstr(mb->clazz->name), "MarkObj")) {
            }
            arraylist_push_back_unsafe(collector->runtime_refer_copy, entry->rvalue);
        }
    }
    GcTempRootTable *temp_roots = &runtime->thrd_info->temp_roots;
    for (i = 0; i < temp_roots->count; i++) {
        arraylist_push_back_unsafe(collector->runtime_refer_copy, temp_roots->entries[i].object);
    }
    _gc_monitor_roots(runtime->thrd_info, collector->runtime_refer_copy);

    //jvm_printf("[%llx] notified\n", (s64) (intptr_t) pruntime->threadInfo->jthread);
    return 0;
}


typedef struct {
    GcCollector *gc;
    GcMarkStack *stack;
    ImmixChunk *hint;
    int parallel;
} MarkContext;

static void mark_reserve(GcMarkStack *stack, u32 needed) {
    if (needed <= (u32) stack->capacity) return;
    u32 limit = UINT32_MAX / sizeof(__refer);
    if (needed > limit) jvm_fatal_oom("gc-mark-stack", SIZE_MAX);
    u32 cap = stack->capacity ? (u32) stack->capacity * 2u : 2048u;
    if (cap > limit) cap = limit;
    if (cap < needed) cap = needed;
    __refer *items = jvm_realloc(stack->items, (u32)(cap * sizeof(__refer)));
    if (!items) jvm_fatal_oom("gc-mark-stack", cap * sizeof(__refer));
    stack->items = items;
    stack->capacity = (s32) cap;
}

/* STW keeps the epoch constant. The only legal concurrent change is
 * another marker claiming this object for the same epoch. */
static inline void _gc_mark_push(MarkContext *ctx, __refer ref) {
    MemoryBlock *mb = (MemoryBlock *) ref;
    if (!mb) return;
    u8 epoch = ctx->gc->mark_cnt;
    if (ctx->parallel) {
        u8 old = ATOMIC_LOAD_ACQUIRE8(&mb->garbage_mark);
        if (old == epoch) return;
#if defined(_MSC_VER)
        if ((u8)_InterlockedCompareExchange8((volatile char *)&mb->garbage_mark,
                                            (char)epoch, (char)old) != old) return;
#elif defined(__GNUC__)
        if (!__atomic_compare_exchange_n(&mb->garbage_mark, &old, epoch, 0,
                                         __ATOMIC_RELAXED, __ATOMIC_RELAXED)) return;
#endif
    } else {
        if (mb->garbage_mark == epoch) return;
        mb->garbage_mark = epoch;
    }
    GcMarkStack *stack = ctx->stack;
    if (stack->count == stack->capacity) mark_reserve(stack, stack->count + 1u);
    stack->items[stack->count++] = ref;
}

/* Weak instances must skip just Reference.target, even when a subclass
 * declares other strong references. Also handles missing offset maps. */
static void _gc_mark_fields_slow(MarkContext *ctx, Instance *ins) {
    s32 weak = GCFLAG_WEAKREFERENCE_GET(ins->mb.gcflag);
    for (JClass *clazz = ins->mb.clazz; clazz; clazz = clazz->superclass) {
        FieldPool *fp = &clazz->fieldPool;
        for (s32 i = 0; i < fp->field_used; i++) {
            FieldInfo *fi = &fp->field[i];
            if (!fi->isrefer || (fi->access_flags & ACC_STATIC) || (weak && fi->is_ref_target)) continue;
            _gc_mark_push(ctx, getFieldRefer(getInstanceFieldPtr(ins, fi)));
        }
    }
}

static inline void _gc_instance_mark(MarkContext *ctx, Instance *ins) {
    JClass *clazz = ins->mb.clazz;
    if (!clazz) return;
    if (clazz->gc_ref_count < 0 || GCFLAG_WEAKREFERENCE_GET(ins->mb.gcflag)) {
        _gc_mark_fields_slow(ctx, ins);
    } else {
        c8 *body = instance_fields(ins);
        const u16 *offsets = clazz->gc_ref_offsets;
        for (s32 i = 0; i < clazz->gc_ref_count; i++) {
            _gc_mark_push(ctx, getFieldRefer(body + offsets[i]));
        }
    }
    _gc_mark_push(ctx, (__refer) clazz);

    if (GCFLAG_JLOADER_GET(ins->mb.gcflag)) {
        //if the instance is created from java.lang.ClassLoader
        PeerClassLoader *pcl = classLoaders_find_by_instance(ctx->gc->jvm, ins);
        if (pcl) {
            // pcl maybe finalized
            HashtableIterator hi;
            hashtable_iterate(pcl->classes, &hi);
            while (hashtable_iter_has_more(&hi)) {
                HashtableValue v = hashtable_iter_next_value(&hi);
                _gc_mark_push(ctx, (__refer) v);
            }
        }
    }
}


static inline void _gc_jarray_mark(MarkContext *ctx, Instance *arr) {
    if (!isDataReferByIndex(arr->mb.arr_type_index)) return;
    s32 length = jarray_length(arr);
    __refer *elements = (__refer *) jarray_body(arr);
    for (s32 i = 0; i < length; i++) {
        _gc_mark_push(ctx, elements[i]);
    }
}

/**
 * mark class static field is used
 * @param clazz class
 */
static inline void _gc_class_mark(MarkContext *ctx, JClass *clazz) {
    s32 i, len;
    // Trace the superclass chain once per class, not once per instance.
    _gc_mark_push(ctx, (__refer) clazz->superclass);
    if (clazz->field_static) {
        ArrayList *fiList = clazz->staticFieldPtrIndex;
        for (i = 0, len = fiList->length; i < len; i++) {
            FieldInfo *fi = arraylist_get_value_unsafe(fiList, i);
            c8 *ptr = getStaticFieldPtr(fi);
            if (ptr) {
                __refer ref = getFieldRefer(ptr);
                _gc_mark_push(ctx, ref);
            }
        }
    }
    if (clazz->ins_class) {
        _gc_mark_push(ctx, (__refer) clazz->ins_class);
    }
    if (clazz->jloader) {
        _gc_mark_push(ctx, (__refer) clazz->jloader);
    }
    if (clazz->component_class) {
        _gc_mark_push(ctx, (__refer) clazz->component_class);
    }
}


static inline void mark_visit(MarkContext *ctx) {
    GcMarkStack *stack = ctx->stack;
    MemoryBlock *mb = (MemoryBlock *) stack->items[--stack->count];
#if _JVM_DEBUG_GARBAGE_DUMP > 0
    _gc_add_obj_count(ctx->gc, mb);
#endif
    ImmixHeap *heap = ctx->gc->immix_heap;
    if (heap && mb->type != MEM_TYPE_CLASS) {
        size_t size = mb->heap_size > 0 ? (size_t) mb->heap_size : sizeof(MemoryBlock);
        if (ctx->parallel) immix_parallel_mark(heap, mb, size, &ctx->hint);
        else immix_collection_mark(heap, mb, size);
    }
    switch (mb->type) {
        case MEM_TYPE_INS: _gc_instance_mark(ctx, (Instance *) mb); break;
        case MEM_TYPE_ARR: _gc_jarray_mark(ctx, (Instance *) mb); break;
        case MEM_TYPE_CLASS: _gc_class_mark(ctx, (JClass *) mb); break;
    }
}

static void _gc_mark_object(GcCollector *collector, __refer ref) {
    MarkContext ctx = {collector, &collector->marks, NULL, 0};
    _gc_mark_push(&ctx, ref);
    while (ctx.stack->count) mark_visit(&ctx);
}

typedef struct {
    GcCollector *gc;
    mtx_t lock;
    cnd_t ready;
    int active;
} MarkTeam;

/* Move already claimed entries under the team lock. Local traversal needs
 * no coordination until a worker donates or exhausts its current batch. */
static void mark_transfer(GcMarkStack *to, GcMarkStack *from, int count) {
    mark_reserve(to, to->count + (u32)count);
    from->count -= count;
    memcpy(to->items + to->count, from->items + from->count, count * sizeof(__refer));
    to->count += count;
}

static int mark_worker(void *arg) {
    MarkTeam *team = arg;
    GcMarkStack local = {0};
    GcMarkStack *queue = &team->gc->marks;
    MarkContext ctx = {team->gc, &local, NULL, 1};
    u32 visited = 0;
    mtx_lock(&team->lock);
    for (;;) {
        /* Empty global work is terminal only after all local stacks drain. */
        while (!queue->count && team->active) {
#if defined(_TTHREAD_WIN32_)
            /* Tinycthread emulates broadcasts with a resettable event.
             * Bound the wait across successive generations of that event. */
            struct timespec until;
            timespec_get(&until, TIME_UTC);
            until.tv_nsec += 5000000L;
            if (until.tv_nsec >= 1000000000L) {
                ++until.tv_sec;
                until.tv_nsec -= 1000000000L;
            }
            cnd_timedwait(&team->ready, &team->lock, &until);
#else
            cnd_wait(&team->ready, &team->lock);
#endif
        }
        if (!queue->count) break;
        mark_transfer(&local, queue, queue->count > 64 ? 64 : (queue->count + 1) / 2);
        team->active++;
        mtx_unlock(&team->lock);
        while (local.count) {
            mark_visit(&ctx);
            if ((++visited & 127u) == 0 && local.count > 1) {
                mtx_lock(&team->lock);
                if (queue->count < 256) {
                    mark_transfer(queue, &local, local.count > 256 ? 128 : local.count / 2);
                    cnd_broadcast(&team->ready);
                }
                mtx_unlock(&team->lock);
            }
        }
        mtx_lock(&team->lock);
        if (!--team->active) cnd_broadcast(&team->ready);
    }
    mtx_unlock(&team->lock);
    if (local.items) jvm_free(local.items);
    return 0;
}

static void mark_parallel(GcCollector *gc) {
    MarkTeam team = {0};
    thrd_t helpers[3];
    int started = 0;
    team.gc = gc;
    if (mtx_init(&team.lock, mtx_plain) == thrd_success) {
        if (cnd_init(&team.ready) == thrd_success) {
            while (started < gc->mark_threads - 1 &&
                   thrd_create(&helpers[started], mark_worker, &team) == thrd_success) started++;
            mark_worker(&team);
            for (int i = 0; i < started; ++i) {
                if (thrd_join(helpers[i], NULL) != thrd_success) abort();
            }
            cnd_destroy(&team.ready);
            if (gc->move_trace) jvm_printf("[IMMIX] mark_workers=%d\n", started + 1);
        }
        mtx_destroy(&team.lock);
    }
    /* If synchronization setup failed, drain the seeded stack serially. */
    MarkContext ctx = {gc, &gc->marks, NULL, 0};
    while (gc->marks.count) mark_visit(&ctx);
}

/**
 * on all threads stoped ,
 * mark thread's localvar and stack refered obj and deep search
 * @return ret
 */
s32 _gc_big_search(GcCollector *collector) {
    /* Gather roots before starting helpers. Weak references, finalization,
     * loader decisions and all movement remain on the coordinator. */
    int parallel = collector->mark_threads > 1 && collector->immix_heap &&
                   collector->jvm->jvm_state == JVM_STATUS_RUNNING;
    MarkContext seed = {collector, &collector->marks, NULL, 0};
    //thread stack frame mark
    s32 i, len;
    for (i = 0, len = collector->runtime_refer_copy->length; i < len; i++) {
        __refer r = arraylist_get_value(collector->runtime_refer_copy, i);
        if (parallel) _gc_mark_push(&seed, r); else _gc_mark_object(collector, r);
    }

    //holder mark
    HashsetIterator hi;
    hashset_iterate(collector->objs_holder, &hi);
    while (hashset_iter_has_more(&hi)) {
        HashsetKey k = hashset_iter_next_key(&hi);
        if (parallel) _gc_mark_push(&seed, k); else _gc_mark_object(collector, k);
    }
    //bootclassloader mark
    HashtableIterator hti;
    hashtable_iterate(collector->jvm->boot_classloader->classes, &hti);
    while (hashtable_iter_has_more(&hti)) {
        HashtableValue v = hashtable_iter_next_value(&hti);
        if (parallel) _gc_mark_push(&seed, v); else _gc_mark_object(collector, v);
    }

    if (parallel) mark_parallel(collector);
    return 0;
}

//=================================  reg unreg ==================================

static s32 _gc_is_alive_in_array(ArrayList *list, MemoryBlock *target) {
    s32 i;
    if (!list) return 0;
    for (i = 0; i < list->length; i++) {
        if ((MemoryBlock *) list->data[i] == target) {
            return 1;
        }
    }
    return 0;
}

MemoryBlock *gc_is_alive(GcCollector *collector, __refer ref) {
    __refer result = hashset_get(collector->objs_holder, ref);
    if (result)return ref;

    if (collector->immix_heap) {
        ImmixHeap *heap = (ImmixHeap *) collector->immix_heap;
        //Alive == not yet reclaimed: start bit present (blocks) or an LOS record.
        if (immix_is_object_start(heap, ref) || immix_is_large_object(heap, ref)) {
            return (MemoryBlock *) ref;
        }
        //fall through to the class linked list below
    }

    MiniJVM *jvm = collector->jvm;
    spin_lock(&collector->lock);
    if (!result) {
        if (_gc_is_alive_in_array(collector->objs_array, ref) ||
            _gc_is_alive_in_array(collector->objs_stage, ref)) {
            result = ref; //don't return ,there is a lock need unlock
        }
    }
    if (!result) {
        s32 i;
        for (i = 0; i < jvm->thread_list->length; i++) {
            Runtime *runtime = threadlist_get(jvm, i);
            if (_gc_is_alive_in_array(runtime->thrd_info->objs_array, ref)) {
                result = ref; //don't return ,there is a lock need unlock
            }
        }
    }
    if (!result) {
        if (jvm->jdwp_enable) {
            Runtime *runtime = jdwp_get_runtime(jvm->jdwpserver);
            if (runtime) {
                if (_gc_is_alive_in_array(runtime->thrd_info->objs_array, ref)) {
                    result = ref; //don't return ,there is a lock need unlock
                }
            }
        }
    }
    spin_unlock(&jvm->collector->lock);
    return (MemoryBlock *) result;
}

/**
 * Add the object to the thread's object list via an external link node.
 * @param runtime Runtime environment
 * @param ref Reference to the object
 * Link metadata exhaustion is fatal because continuing would make the object
 * invisible to the classic collector.
 */
void gc_obj_reg(Runtime *runtime, __refer ref) {
    if (!ref)return;
    MemoryBlock *mb = (MemoryBlock *) ref;
    if (GCFLAG_REG_GET(mb->gcflag)) {
        return;
    }
    JavaThreadInfo *ti = runtime->thrd_info;
    if (!ti->objs_array) {
        jvm_fatal_oom("gc-thread-objs-array", 0);
    }
    if (!arraylist_push_back_unsafe(ti->objs_array, mb)) {
        jvm_fatal_oom("gc-object-array", sizeof(ArrayListValue));
    }
    GCFLAG_REG_SET(mb->gcflag);
    ti->objs_heap_of_thread += mb->heap_size;

#ifdef HARD_LIMIT
    //HARD_LIMIT define will limit heap use alaways less than MAX_HEAP_SIZE
    //but the performance down
    while (MAX_HEAP_SIZE *GARBAGE_OVERLOAD/ 100 - collector->obj_heap_size < 0) {
        jthread_block_enter(runtime);
        jthread_block_exit(runtime); //for jthread pause waiting for gc
    }
#endif

#if _JVM_DEBUG_GARBAGE_DUMP > 1
    Utf8String *sus = utf8_create();
    _gc_get_obj_name(runtime->jvm->collector, mb, sus);
    getRuntimeStackWithOutReturn(runtime, sus);
    jvm_printf("R: [%llx]%s\n", (s64) (intptr_t) mb, utf8_cstr(sus));
    utf8_destroy(sus);
#endif
}

/**
 * Splice the thread's link list into the GC's temporary list.
 * Move the thread's jobject to garbage collection.
 * @param runtime Runtime environment
 */
void gc_move_objs_thread_2_gc(Runtime *runtime) {
    if (runtime) {
        JavaThreadInfo *ti = runtime->thrd_info;
        GcCollector *collector = runtime->jvm->collector;
        //lock
        spin_lock(&collector->lock);
        {
            ArrayList *from = ti->objs_array;
            if (from && from->length > 0) {
#if _JVM_DEBUG_GARBAGE_DUMP > 1
                s32 di;
                for (di = 0; di < from->length; di++) {
                    Utf8String *sus = utf8_create();
                    _gc_get_obj_name(runtime->jvm->collector, from->data[di], sus);
                    jvm_printf("M: %s[%llx]\n", utf8_cstr(sus), (s64) (intptr_t) from->data[di]);
                    utf8_destroy(sus);
                }
#endif
                {
                    /* stage, NOT objs_array: the classic finalize/sweep walks
                     * iterate objs_array with the world running, so hand-offs
                     * must only join it under STW (the splice below) */
                    s32 di;
                    for (di = 0; di < from->length; di++) {
                        if (!arraylist_push_back_unsafe(collector->objs_stage, from->data[di])) {
                            jvm_fatal_oom("gc-object-array", sizeof(ArrayListValue));
                        }
                    }
                }
                collector->obj_heap_size += ti->objs_heap_of_thread;
                arraylist_clear(from);
                ti->objs_heap_of_thread = 0;
            }
        }
        spin_unlock(&collector->lock);
    }
}

/* Joins the staged hand-offs into the main registration array. Must run
 * under STW: after this only the GC thread touches objs_array until the
 * cycle completes (classic sweep runs post-resume). */
static void _gc_splice_stage(GcCollector *collector) {
    ArrayList *stage = collector->objs_stage;
    s32 di;
    for (di = 0; di < stage->length; di++) {
        if (!arraylist_push_back_unsafe(collector->objs_array, stage->data[di])) {
            jvm_fatal_oom("gc-object-array", sizeof(ArrayListValue));
        }
    }
    arraylist_clear(stage);
}

void gc_obj_hold(GcCollector *collector, __refer ref) {
    if (ref) {
        hashset_put(collector->objs_holder, ref);
    }
}

void gc_obj_release(GcCollector *collector, __refer ref) {
    if (ref) {
        hashset_remove(collector->objs_holder, ref, 0);
    }
}
