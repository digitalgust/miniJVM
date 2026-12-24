//
// Created by gust on 2017/8/8.
//

#ifndef MINI_JVM_UTIL_H
#define MINI_JVM_UTIL_H

#ifdef __cplusplus
extern "C" {



#endif

#include "jvm.h"
#include "jdwp.h"

/* All filesystem paths are UTF-8. Windows implementations use UTF-16 and
 * extended paths; callers free returned strings and directory entry names. */
#include <sys/stat.h>
#if defined(_WIN32)
typedef struct _stat64 MiniFileStat;
typedef struct MiniDirectory MiniDirectory;
#else
#include <dirent.h>
typedef struct stat MiniFileStat;
typedef DIR MiniDirectory;
#endif
FILE *mini_fs_fopen(const char *path, const char *mode);
int mini_fs_stat(const char *path, MiniFileStat *info);
int mini_fs_mkdir(const char *path);
int mini_fs_chmod(const char *path, int mode);
int mini_fs_rename(const char *old_path, const char *new_path);
int mini_fs_remove(const char *path);
char *mini_fs_getcwd(void);
char *mini_fs_realpath(const char *path);
MiniDirectory *mini_fs_opendir(const char *path);
char *mini_fs_readdir(MiniDirectory *dir);
void mini_fs_closedir(MiniDirectory *dir);

#define NANO_2_SEC_SCALE 1000000000
#define NANO_2_MILLS_SCALE 1000000
#define MILL_2_SEC_SCALE 1000

//======================= utils =============================
s32 isDir(Utf8String *path);

void swap_endian_little_big(u8 *ptr, s32 size);

s32 getDataTypeIndex(c8 ch);

c8 *getDataTypeFullName(c8 ch);

u8 getDataTypeTagByName(Utf8String *name);

s32 isDataReferByTag(c8 c);

s32 isData8ByteByTag(c8 c);

s32 isDataReferByIndex(s32 index);

u8 getDataTypeTag(s32 index);

s64 currentTimeMillis(void);

s64 nanoTime(void);

s64 threadSleep(s64 ms);

s32 sys_properties_load(MiniJVM *jvm);

void sys_properties_dispose(MiniJVM *jvm);

/* Owned snapshot, or NULL for a missing property. */
Utf8String *sys_property_copy(MiniJVM *jvm, Utf8String *key);
void sys_properties_set_c(MiniJVM *jvm, c8 const *key, c8 const *val);

void instance_release_from_thread(Instance *ref, Runtime *runtime);

s32 instance_hold_to_thread(Instance *ins, Runtime *runtime);

void invoke_deepth(Runtime *runtime);

void printDumpOfClasses(void);


Instance *exception_create(s32 exception_type, Runtime *runtime);

/* Dispatch error paths must never push a NULL exception reference. */
Instance *exception_create_dispatch(s32 exception_type, Runtime *runtime);

Instance *exception_create_str(s32 exception_type, Runtime *runtime, c8 const *errmsg);

s32 exception_throw_out_of_memory(Runtime *runtime);

void exception_throw(s32 exception_type, Runtime *runtime, c8 const *errmsg);

Instance *method_type_create(Runtime *runtime, Instance *jloader, Utf8String *desc);

Instance *method_handle_create(Runtime *runtime, MethodInfo *mi, s32 kind);

Instance *method_handles_lookup_create(Runtime *runtime, JClass *caller);


/**
 * get instance field value address
 * @param ins ins
 * @param fi fi
 * @return addr
 */
static inline c8 *getInstanceFieldPtr(Instance *ins, FieldInfo *fi) {
    return instance_fields(ins) + fi->offset_instance;
}

static inline c8 *getInstanceFieldPtrByOffset(Instance *ins, u16 offset) {
    return instance_fields(ins) + offset;
}

static inline c8 *getStaticFieldPtr(FieldInfo *fi) {
    return &(fi->_this_class->field_static[fi->offset]);
}


static inline void setFieldInt(c8 *ptr, s32 v) {
    *((s32 *) ptr) = v;
}

static inline void setFieldRefer(c8 *ptr, __refer v) {
    *((__refer *) ptr) = v;
}

static inline void setFieldLong(c8 *ptr, s64 v) {
    *((s64 *) ptr) = v;
}

static inline void setFieldShort(c8 *ptr, s16 v) {
    *((s16 *) ptr) = v;
}

static inline void setFieldByte(c8 *ptr, s8 v) {
    *((s8 *) ptr) = v;
}

static inline void setFieldDouble(c8 *ptr, f64 v) {
    *((f64 *) ptr) = v;
}

static inline void setFieldFloat(c8 *ptr, f32 v) {
    *((f32 *) ptr) = v;
}

static inline s32 getFieldInt(c8 *ptr) {
    return *((s32 *) ptr);
}

static inline __refer getFieldRefer(c8 *ptr) {
    return *((__refer *) ptr);
}

static inline s16 getFieldShort(c8 *ptr) {
    return *((s16 *) ptr);
}

static inline u16 getFieldChar(c8 *ptr) {
    return *((u16 *) ptr);
}

static inline s8 getFieldByte(c8 *ptr) {
    return *((s8 *) ptr);
}

static inline s64 getFieldLong(c8 *ptr) {
    return *((s64 *) ptr);
}

static inline f32 getFieldFloat(c8 *ptr) {
    return *((f32 *) ptr);
}


static inline f64 getFieldDouble(c8 *ptr) {
    return *((f64 *) ptr);
}

s32 getLineNumByIndex(CodeAttribute *ca, s32 offset);

s32 _loadFileContents(c8 const *file, ByteBuf *buf);

ByteBuf *load_file_from_classpath(PeerClassLoader *cloader, Utf8String *path);


//===============================    实例化 java.lang.Class  ==================================

Instance *insOfJavaLangClass_create_get(Runtime *runtime, JClass *clazz);

void insOfJavaLangClass_set_classHandle(Runtime *runtime, Instance *insOfJavaLangClass, JClass *handle);

JClass *insOfJavaLangClass_get_classHandle(Runtime *runtime, Instance *insOfJavaLangClass);


////======================= jstring =============================

Instance *jstring_create(Utf8String *src, Runtime *runtime);

Instance *jstring_create_cstr(c8 const *cstr, Runtime *runtime);

void jstring_set_count(Instance *jstr, s32 count, Runtime *runtime);

s32 jstring_get_count(Instance *jstr, Runtime *runtime);

s32 jstring_get_offset(Instance *jstr, Runtime *runtime);

void jstring_set_offset(Instance *jstr, s32 offset, Runtime *runtime);

c8 *jstring_get_value_ptr(Instance *jstr, Runtime *runtime);

Instance *jstring_get_value_array(Instance *jstr, Runtime *runtime);

u16 jstring_char_at(Instance *jstr, s32 index, Runtime *runtime);

s32 jstring_index_of(Instance *jstr, u16 ch, s32 startAt, Runtime *runtime);

s32 jstring_equals(Instance *jstr1, Instance *jstr2, Runtime *runtime);

s32 jstring_2_utf8(Instance *jstr, Utf8String *utf8, Runtime *runtime);

CStringArr *cstringarr_create(Instance *jstr_arr);

void cstringarr_destroy(CStringArr *);

void referarr_destroy(CStringArr *ref_arr);

ReferArr *referarr_create(Instance *jobj_arr);

void referarr_2_jlongarr(ReferArr *ref_arr, Instance *jlong_arr);

////======================= thread =============================


void threadlist_add(Runtime *r);

void threadlist_remove(Runtime *r);

Runtime *threadlist_get(MiniJVM *jvm, s32 i);

s32 threadlist_count_none_daemon(MiniJVM *jvm);

s32 threadlist_count_active(MiniJVM *jvm);

s64 threadlist_sum_heap(MiniJVM *jvm);

void thread_stop_all(MiniJVM *jvm);


s32 vm_share_trylock(MiniJVM *jvm);

void vm_share_lock(MiniJVM *jvm);

void vm_share_unlock(MiniJVM *jvm);

/* Temporarily release and later restore the caller's full recursive depth. */
u32 vm_share_unlock_all(MiniJVM *jvm);
void vm_share_relock(MiniJVM *jvm, u32 depth);

void vm_share_wait(MiniJVM *jvm);

void vm_share_timedwait(MiniJVM *jvm, s64 ms);

/* Caller holds vm_share_lock(). Waits out a GC world-stop gate while exposing
 * this Runtime as safely blocked to the collector. */
void vm_share_wait_gc_class_gate(Runtime *runtime);

void vm_share_notify(MiniJVM *jvm);

void vm_share_notifyall(MiniJVM *jvm);


JavaThreadInfo *threadinfo_create(void);

void threadinfo_destroy(JavaThreadInfo *threadInfo);

s32 jthread_init(MiniJVM *jvm, Instance *jthread);

s32 jthread_dispose(Instance *jthread, Runtime *runtime);

s32 jthread_run(void *para);

s32 jthread_run_finalize(Runtime *runtime);

thrd_t jthread_start(Instance *ins, Runtime *parent);

s32 jthread_get_daemon_value(Instance *ins, Runtime *runtime);

__refer jthread_get_stackframe_value(MiniJVM *jvm, Instance *ins);

void jthread_set_stackframe_value(MiniJVM *jvm, Instance *ins, void *val);

__refer jthread_get_name_value(MiniJVM *jvm, Instance *ins);

/* Acquire the state before using a monitor pointer. Monitors are never
 * deflated on live objects. The plain word can change during inflation. */
static inline ThreadLock *jthreadlock_get(MemoryBlock *mb) {
    return (ATOMIC_LOAD_ACQUIRE8(&mb->gcflag) & GCFLAG_WORD_MASK) == GCWORD_MONITOR
           ? (ThreadLock *) mb->mark_word : NULL;
}

s32 object_identity_hash(Runtime *runtime, Instance *object);

void jthreadlock_create(Runtime *runtime, MemoryBlock *mb);

void jthreadlock_destroy(MemoryBlock *mb);

s32 jthread_lock(MemoryBlock *mb, Runtime *runtime);

s32 jthread_unlock(MemoryBlock *mb, Runtime *runtime);

s32 jthread_notify(MemoryBlock *mb, Runtime *runtime);

s32 jthread_notifyAll(MemoryBlock *mb, Runtime *runtime);

s32 jthread_waitTime(MemoryBlock *mb, Runtime *runtime, s64 waitms);

s32 jthread_wakeup(Runtime *runtime);

void jthread_release_all_owned(Runtime *runtime);

void jthread_assert_no_owned_locks(JavaThreadInfo *ti);

s32 jthread_sleep(Runtime *runtime, s64 ms);

s32 jthread_yield(Runtime *runtime);

s32 jthread_interrupt(Runtime *rt_thread);

s32 jthread_resume(Runtime *runtime);

s32 jthread_suspend(Runtime *runtime);

void jthread_block_exit(Runtime *runtime);

void jthread_block_enter(Runtime *runtime);

s32 check_throw_interruptexception(Runtime *runtime);

s32 check_suspend_and_pause(Runtime *runtime);
s32 check_java_poll(Runtime *runtime);

void thread_add_held_lock(Runtime *runtime, MemoryBlock *lock);

void thread_remove_held_lock(Runtime *runtime, MemoryBlock *lock);

s32 thread_owns_lock(Runtime *runtime, MemoryBlock *lock);

void temporarily_resume_for_lock_release(Runtime *suspended_thread, MemoryBlock *lock);

// JDWP条件检查宏
#define IS_JDWP_ENABLED(runtime) ((runtime)->jvm && (runtime)->jvm->jdwp_enable != 0)

void thread_lock_dispose(ThreadLock *lock);

void thread_lock_init(ThreadLock *lock);


static inline Runtime *_runtime_alloc() {
    Runtime *runtime = (Runtime *) jvm_calloc(sizeof(Runtime));
    runtime->jnienv = &jnienv;
    return runtime;
}

/**
 * runtime 的创建和销毁会极大影响性能，因此对其进行缓存
 * @param parent runtime of parent
 * @return runtime
 */
static inline Runtime *runtime_create_child_inl(Runtime *parent) {
    JavaThreadInfo *thrd_info = parent->thrd_info;
    Runtime *runtime = thrd_info->runtime_pool_head;
    if (runtime) {
        thrd_info->runtime_pool_head = runtime->next;
    } else {
        runtime = _runtime_alloc();
        runtime->jvm = parent->jvm;
        runtime->stack = parent->stack;
        runtime->thrd_info = thrd_info;
    }
    runtime->parent = parent;
    parent->son = runtime;
    runtime->jdwp_bp_skip_pc = NULL; //pooled runtime may carry a stale skip pc
    return runtime;
}

static inline Runtime *runtime_create_inl(Runtime *parent) {
    if (parent) return runtime_create_child_inl(parent);
    Runtime *runtime = _runtime_alloc();
    runtime->stack = stack_create(MAX_STACK_SIZE_DEFAULT);
    runtime->thrd_info = threadinfo_create();
    runtime->thrd_info->top_runtime = runtime;
    return runtime;
}

static inline void runtime_recycle_child_inl(Runtime *runtime) {
    JavaThreadInfo *thrd_info = runtime->thrd_info;
    runtime->next = thrd_info->runtime_pool_head;
    thrd_info->runtime_pool_head = runtime;
}

static inline void runtime_destroy_inl(Runtime *runtime) {
    JavaThreadInfo *thrd_info = runtime->thrd_info;
    Runtime *top_runtime = thrd_info->top_runtime;
    if (top_runtime != runtime) {
        runtime_recycle_child_inl(runtime);
    } else {
        Runtime *next = thrd_info->runtime_pool_head;
        while (next) {
            Runtime *r = next;
            next = r->next;
            jvm_free(r);
        }

        stack_destroy(runtime->stack);
        thrd_info->runtime_pool_head = NULL;
        threadinfo_destroy(thrd_info);
        jvm_free(runtime);
    }
}

static inline void runtime_clear_stacktrack(Runtime *runtime) {
    arraylist_clear(runtime->thrd_info->stacktrack);
    arraylist_clear(runtime->thrd_info->lineNo);
}

////======================= array =============================

/* Only for bytecode allocation sites with a published operand stack. */
Instance *instance_create_at_safepoint(Runtime *runtime, JClass *clazz);
Instance *jarray_create_by_class_at_safepoint(Runtime *runtime, s32 count, JClass *clazz);
Instance *jarray_create_by_type_index_at_safepoint(Runtime *runtime, s32 count, s32 typeIdx);

Instance *jarray_create_by_class(Runtime *runtime, s32 count, JClass *clazz);

Instance *jarray_create_by_type_name(Runtime *runtime, s32 count, Utf8String *name, Instance *jloader);

Instance *jarray_create_by_type_index(Runtime *runtime, s32 count, s32 typeIdx);

JClass *array_class_get_by_name(Runtime *runtime, Instance *jloader, Utf8String *name);

JClass *array_class_get_by_typetag(Runtime *runtime, Utf8String *tag);

JClass *array_class_create_get(Runtime *runtime, Instance *jloader, Utf8String *desc);

JClass *array_class_get_by_index(Runtime *runtime, s32 typeIdx);

s32 jarray_destroy(Instance *arr);

Instance *jarray_multi_create(Runtime *runtime, s32 *dim, s32 dim_size, Utf8String *desc, s32 deep);

s32 jarray_reference_store_check(Instance *arr, Instance *value);

s32 jvm_float_to_int(f32 value);

s32 jvm_double_to_int(f64 value);

s64 jvm_float_to_long(f32 value);

s64 jvm_double_to_long(f64 value);

void jarray_set_field(Instance *arr, s32 index, s64 val);

s64 jarray_get_field(Instance *arr, s32 index);

c8 *getFieldPtr_byName_c(Instance *instance, c8 const *pclassName, c8 const *pfieldName, c8 const *pfieldType, Runtime *runtime);

c8 *getFieldPtr_byName(Instance *instance, Utf8String *clsName, Utf8String *fieldName, Utf8String *fieldType, Runtime *runtime);

JClass *classes_get_c(MiniJVM *jvm, Instance *jloader, c8 const *clsName);

JClass *classes_get(MiniJVM *jvm, Instance *jloader, Utf8String *clsName);

JClass *classes_load_get_without_resolve(Instance *jloader, Utf8String *ustr, Runtime *runtime);

JClass *classes_load_get_with_resolve(Instance *jloader, Utf8String *ustr, Runtime *runtime);

JClass *classes_load_get_with_clinit_c(Instance *jloader, c8 const *pclassName, Runtime *runtime);

s32 classes_put(MiniJVM *jvm, JClass *clazz);

JClass *classes_load_get_with_clinit(Instance *jloader, Utf8String *ustr, Runtime *runtime);

JClass *primitive_class_create_get(Runtime *runtime, Utf8String *ustr);

s32 classes_loaded_count_unsafe(MiniJVM *jvm);

s32 classes_remove(MiniJVM *jvm, JClass *clazz);

Instance *build_stack_element(Runtime *runtime, Runtime *target);

/* Return readable socket bytes, or 0 for an invalid socket or query failure. */
s32 os_socket_available(s32 fd);

void os_get_lang(Utf8String *buf);

void os_get_uuid(MiniJVM *jvm, Utf8String *buf);

#ifdef __cplusplus
}
#endif

#endif //MINI_JVM_UTIL_H
