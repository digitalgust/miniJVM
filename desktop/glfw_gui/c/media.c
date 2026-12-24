//
// Created by Gust on 2018/2/1.
//


#include "jvm_util.h"
#include "jvm.h"
#include "media.h"

#if defined(_WIN32)
#define JNI_LIB_EXPORT __declspec(dllexport)
#else
#define JNI_LIB_EXPORT __attribute__((visibility("default")))
#endif

static void gui_load(MiniJVM *jvm, const MiniJVMNativeGC2 *gc) {
    memset(&refers, 0, sizeof(GlobeRefer));
    JniEnv *env = jvm->env;
    refers.jvm = jvm;
    refers.env = env;
    refers.gc = gc;
    s32 (*reg)(MiniJVM *, java_native_method *, s32) = gc ? gc->v1.register_methods : env->native_reg_lib;

    refers.runtime_list_lock_initialized = ma_mutex_init(&refers.runtime_list_lock) == MA_SUCCESS;

    reg(jvm, ptr_GlfwFuncTable(), count_GlfwFuncTable());
    reg(jvm, ptr_MiniAudioFuncTable(), count_MiniAudioFuncTable());
    reg(jvm, ptr_GLFuncTable(), count_GLFuncTable());
    reg(jvm, ptr_NutilFuncTable(), count_NutilFuncTable());
}

JNI_LIB_EXPORT void JNI_OnLoad(MiniJVM *jvm) {
    gui_load(jvm, NULL);
}

JNI_LIB_EXPORT const MiniJVMNativeEntry2 MiniJVM_NativeGC_v2 = {JNI_OnLoad, gui_load};

JNI_LIB_EXPORT void JNI_OnUnload(MiniJVM *jvm) {
    JniEnv *env = jvm->env;
    env->native_remove_lib(jvm, ptr_GlfwFuncTable());
    env->native_remove_lib(jvm, ptr_MiniAudioFuncTable());
    env->native_remove_lib(jvm, ptr_GLFuncTable());
    env->native_remove_lib(jvm, ptr_NutilFuncTable());

    if (refers.runtime_list_lock_initialized) {
        ma_mutex_lock(&refers.runtime_list_lock);
        refers.runtime_registry_shutting_down = 1;
        CallbackRuntimeEntry *runtime_entries = refers.runtime_list;
        CallbackRuntimeEntry *audio_entries = refers.audio_runtime_list;
        refers.runtime_list = NULL;
        refers.audio_runtime_list = NULL;
        ma_mutex_unlock(&refers.runtime_list_lock);
        while (runtime_entries) {
            CallbackRuntimeEntry *next = runtime_entries->next;
            if (runtime_entries->runtime) {
                env->thread_unboundle(runtime_entries->runtime);
                env->runtime_destory(runtime_entries->runtime);
            }
            free(runtime_entries);
            runtime_entries = next;
        }
        while (audio_entries) {
            CallbackRuntimeEntry *next = audio_entries->next;
            if (audio_entries->runtime) {
                env->thread_unboundle(audio_entries->runtime);
                env->runtime_destory(audio_entries->runtime);
            }
            free(audio_entries);
            audio_entries = next;
        }
        ma_mutex_uninit(&refers.runtime_list_lock);
        refers.runtime_list_lock_initialized = 0;
    }
}

static intptr_t current_thread_key(JniEnv *env) {
#if defined(_TTHREAD_WIN32_)
    /* thrd_current() returns the same -2 pseudo-handle on Windows. */
    (void) env;
    return (intptr_t) GetCurrentThreadId();
#else
    return (intptr_t) env->thrd_current();
#endif
}

static CallbackRuntimeEntry *get_or_create_runtime(CallbackRuntimeEntry **entries, intptr_t key, intptr_t thread_key, JniEnv *env) {
    CallbackRuntimeEntry *entry = *entries;
    while (entry) {
        if (entry->key == key && entry->thread_key == thread_key) return entry;
        entry = entry->next;
    }

    Runtime *runtime = env->runtime_create(refers.jvm);
    if (!runtime) return NULL;
    env->thread_boundle(runtime);
    if (!runtime->thrd_info->jthread) {
        env->runtime_destory(runtime);
        return NULL;
    }
    env->jthread_set_daemon_value(runtime->thrd_info->jthread, runtime, 1);

    entry = (CallbackRuntimeEntry *) calloc(1, sizeof(CallbackRuntimeEntry));
    if (!entry) {
        env->thread_unboundle(runtime);
        env->runtime_destory(runtime);
        return NULL;
    }
    // V2 owns the full callback scope. Older VMs bracket only execute_method.
    if (!refers.gc && entries == &refers.audio_runtime_list) env->jthread_block_enter(runtime);
    entry->key = key;
    entry->thread_key = thread_key;
    entry->runtime = runtime;
    entry->next = *entries;
    *entries = entry;
    return entry;
}

static void destroy_runtime_entry(JniEnv *env, CallbackRuntimeEntry *entry) {
    if (entry->runtime) {
        env->thread_unboundle(entry->runtime);
        env->runtime_destory(entry->runtime);
    }
    free(entry);
}

Runtime *getRuntimeCurThread(JniEnv *env) {
    if (env->get_jvm_state(refers.jvm) != JVM_STATUS_RUNNING) {
        return NULL;
    }
    if (!refers.runtime_list_lock_initialized) return NULL;
    intptr_t thread_key = current_thread_key(env);
    ma_mutex_lock(&refers.runtime_list_lock);
    CallbackRuntimeEntry *entry = refers.runtime_registry_shutting_down ? NULL
            : get_or_create_runtime(&refers.runtime_list, thread_key, 0, env);
    Runtime *runtime = entry ? env->getLastSon(entry->runtime) : NULL;
    ma_mutex_unlock(&refers.runtime_list_lock);

    return runtime;//
}

Runtime *acquireRuntimeForAudioDevice(JniEnv *env, void *device, CallbackRuntimeEntry **lease) {
    if (!lease) return NULL;
    *lease = NULL;
    if (!device || !refers.runtime_list_lock_initialized
            || env->get_jvm_state(refers.jvm) != JVM_STATUS_RUNNING) {
        return NULL;
    }
    intptr_t thread_key = current_thread_key(env);
    ma_mutex_lock(&refers.runtime_list_lock);
    CallbackRuntimeEntry *entry = refers.runtime_registry_shutting_down ? NULL
            : get_or_create_runtime(&refers.audio_runtime_list, (intptr_t) device, thread_key, env);
    Runtime *runtime = NULL;
    if (entry) {
        runtime = env->getLastSon(entry->runtime);
        if (runtime) {
            entry->active_callbacks++;
            *lease = entry;
        }
    }
    ma_mutex_unlock(&refers.runtime_list_lock);
    if (runtime && refers.gc) refers.gc->callback_scope(runtime, 1);
    return runtime;
}

void releaseRuntimeForAudioCallback(JniEnv *env, CallbackRuntimeEntry *lease) {
    if (!lease || !refers.runtime_list_lock_initialized) return;
    if (refers.gc) refers.gc->callback_scope(lease->runtime, 0);
    CallbackRuntimeEntry *destroy = NULL;
    ma_mutex_lock(&refers.runtime_list_lock);
    if (lease->active_callbacks > 0) lease->active_callbacks--;
    if (lease->retired && lease->active_callbacks == 0) destroy = lease;
    ma_mutex_unlock(&refers.runtime_list_lock);
    if (destroy) destroy_runtime_entry(env, destroy);
}

void releaseRuntimeForAudioDevice(JniEnv *env, void *device) {
    if (!device || !refers.runtime_list_lock_initialized) return;
    ma_mutex_lock(&refers.runtime_list_lock);
    CallbackRuntimeEntry **link = &refers.audio_runtime_list;
    CallbackRuntimeEntry *removed = NULL;
    while (*link) {
        CallbackRuntimeEntry *entry = *link;
        if (entry->key == (intptr_t) device) {
            *link = entry->next;
            entry->retired = 1;
            if (entry->active_callbacks == 0) {
                entry->next = removed;
                removed = entry;
            } else {
                entry->next = NULL;
            }
        } else {
            link = &entry->next;
        }
    }
    ma_mutex_unlock(&refers.runtime_list_lock);
    while (removed) {
        CallbackRuntimeEntry *next = removed->next;
        destroy_runtime_entry(env, removed);
        removed = next;
    }
}

/* ===============================================================
 *
 *                          DEMO
 *
 * ===============================================================*/
extern void *get_proc(const char *namez);

s64 get_gl_proc(const char *namez) {
    void *ptr = get_proc(namez);
    return (s64) (intptr_t) ptr;
}

int main(void) {

    return 0;
}
