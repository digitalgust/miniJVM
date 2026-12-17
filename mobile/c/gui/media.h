//
// Created by gust on 2018/1/17.
//

#ifndef JNI_GUI_JNI_GLFW_H
#define JNI_GUI_JNI_GLFW_H

//tag dont delete this line, builder will auto insert here



#define NUTIL_API extern

#include <minial/miniaudio.h>

typedef struct _GlobeRefer GlobeRefer;
typedef struct _CallbackRuntimeEntry CallbackRuntimeEntry;
extern GlobeRefer refers;
void glfm_init_callbacks(void);
void glfm_unload_callbacks(void);

__refer ptr_GLFuncTable();

s32 count_GLFuncTable();

__refer ptr_GlfmFuncTable();

s32 count_GlfmFuncTable();

__refer ptr_NanovgFuncTable();

s32 count_NanovgFuncTable();


__refer ptr_MiniAudioFuncTable();

s32 count_MiniAudioFuncTable();

//
Runtime *getRuntimeCurThread(JniEnv *env);
Runtime *acquireRuntimeForAudioDevice(JniEnv *env, void *device, CallbackRuntimeEntry **lease);
void releaseRuntimeForAudioCallback(JniEnv *env, CallbackRuntimeEntry *lease);
void releaseRuntimeForAudioDevice(JniEnv *env, void *device);

s64 get_gl_proc(const char *namez);

struct _GlobeRefer {
    MiniJVM *jvm;
    JniEnv *env;
    //
    MethodInfo *_callback_minial_on_send_frames;
    MethodInfo *_callback_minial_on_recv_frames;
    MethodInfo *_callback_minial_on_stop;
    
    //
    CallbackRuntimeEntry *runtime_list;
    CallbackRuntimeEntry *audio_runtime_list;
    ma_mutex runtime_list_lock;
    s8 runtime_list_lock_initialized;
    s8 runtime_registry_shutting_down;
};

struct _CallbackRuntimeEntry {
    intptr_t key;
    intptr_t thread_key;
    Runtime *runtime;
    s32 active_callbacks;
    s8 retired;
    CallbackRuntimeEntry *next;
};


// dont delete the comment .for generate jni
/*

 */
//implementation



#endif //JNI_GUI_JNI_GLFW_H
