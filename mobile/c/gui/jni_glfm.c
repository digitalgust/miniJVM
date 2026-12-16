/* nuklear - 1.32.0 - public domain */
#define WIN32_LEAN_AND_MEAN

#include <stdio.h>
#include <string.h>
#include <math.h>

#include "glfm.h"
#include "linmath.h"

//#define STB_IMAGE_IMPLEMENTATION

//#include "deps/include/stb_image.h"

#include "jvm.h"
#include "media.h"

extern const char *glfmGetResRoot();

extern int gladLoadGLES2Loader(void *fun);

GlobeRefer refers;


/* ==============================   local tools  =================================*/


Instance *createJavaString(Runtime *runtime, c8 *cstr) {
    if (cstr == NULL) {
        return NULL;
    }
    JniEnv *env = runtime->jnienv;
    Utf8String *ustr = env->utf8_create_part_c(cstr, 0, strlen(cstr));
    Instance *jstr = env->jstring_create(ustr, runtime);
    env->utf8_destory(ustr);
    return jstr;
}

/* ==============================   jni callback =================================*/
static void _callback_error_before_init(int error, const char *description) {
    fprintf(stderr, "GLFM Error: %s\n", description);
}

static void _callback_surface_error(GLFMDisplay *window, const char *description) {
    if (refers._callback_surface_error) {
        Runtime *runtime = getRuntimeCurThread(refers.env);
        JniEnv *env = refers.env;
        env->push_ref(runtime->stack, refers.glfm_callback);
        env->push_long(runtime->stack, (s64) (intptr_t) window);
        Instance *jstr = createJavaString(runtime, description);
        env->push_ref(runtime->stack, jstr);

        s32 ret = env->execute_method(refers._callback_surface_error, runtime);
        if (ret == RUNTIME_STATUS_ERROR) {
        } else if (ret == RUNTIME_STATUS_EXCEPTION) {
            env->print_exception(runtime);
        }
    }
}

static bool _callback_key(GLFMDisplay *window, GLFMKey key, GLFMKeyAction action, int mods) {
    if (refers._callback_key) {
        Runtime *runtime = getRuntimeCurThread(refers.env);
        JniEnv *env = refers.env;
        env->push_ref(runtime->stack, refers.glfm_callback);
        env->push_long(runtime->stack, (s64) (intptr_t) window);
        env->push_int(runtime->stack, key);
        env->push_int(runtime->stack, action);
        env->push_int(runtime->stack, mods);

        s32 ret = env->execute_method(refers._callback_key, runtime);
        if (ret == RUNTIME_STATUS_ERROR) {
        } else if (ret == RUNTIME_STATUS_EXCEPTION) {
            env->print_exception(runtime);
        } else {
            return env->pop_int(runtime->stack);
        }
    }
    return false;
}

static void _callback_character(GLFMDisplay *window, const char *utf8, int modifiers) {
    if (refers._callback_character) {
        Runtime *runtime = getRuntimeCurThread(refers.env);
        JniEnv *env = refers.env;
        env->push_ref(runtime->stack, refers.glfm_callback);
        env->push_long(runtime->stack, (s64) (intptr_t) window);
        Instance *ins = createJavaString(runtime, utf8);
        env->push_ref(runtime->stack, ins);
        env->push_int(runtime->stack, modifiers);

        s32 ret = env->execute_method(refers._callback_character, runtime);
        if (ret == RUNTIME_STATUS_ERROR) {
        } else if (ret == RUNTIME_STATUS_EXCEPTION) {
            env->print_exception(runtime);
        }
    }
}

static void _callback_render(GLFMDisplay *window) {
    if (refers._callback_render) {
        Runtime *runtime = getRuntimeCurThread(refers.env);
        JniEnv *env = refers.env;
        env->push_ref(runtime->stack, refers.glfm_callback);
        env->push_long(runtime->stack, (s64) (intptr_t) window);

        s32 ret = env->execute_method(refers._callback_render, runtime);
        if (ret == RUNTIME_STATUS_ERROR) {
            exit(ret);
        } else if (ret == RUNTIME_STATUS_EXCEPTION) {
            env->print_exception(runtime);
        }
    }
}

void _callback_memory_warning(GLFMDisplay *window) {
    if (refers._callback_memory_warning) {
        Runtime *runtime = getRuntimeCurThread(refers.env);
        JniEnv *env = refers.env;
        env->push_ref(runtime->stack, refers.glfm_callback);
        env->push_long(runtime->stack, (s64) (intptr_t) window);
        s32 ret = env->execute_method(refers._callback_memory_warning, runtime);
        if (ret == RUNTIME_STATUS_ERROR) {
        } else if (ret == RUNTIME_STATUS_EXCEPTION) {
            env->print_exception(runtime);
        }
    }
}

void _callback_keyboard_visible(GLFMDisplay *window, bool visible, f64 x, f64 y, f64 w, f64 h) {
    if (refers._callback_keyboard_visible) {
        Runtime *runtime = getRuntimeCurThread(refers.env);
        JniEnv *env = refers.env;
        env->push_ref(runtime->stack, refers.glfm_callback);
        env->push_long(runtime->stack, (s64) (intptr_t) window);
        env->push_int(runtime->stack, visible);
        env->push_double(runtime->stack, x);
        env->push_double(runtime->stack, y);
        env->push_double(runtime->stack, w);
        env->push_double(runtime->stack, h);

        s32 ret = env->execute_method(refers._callback_keyboard_visible, runtime);
        if (ret == RUNTIME_STATUS_ERROR) {
        } else if (ret == RUNTIME_STATUS_EXCEPTION) {
            env->print_exception(runtime);
        }
    }
}

bool _callback_touch(GLFMDisplay *window, s32 touch, GLFMTouchPhase phase, f64 x, f64 y) {
    if (refers._callback_touch) {
        Runtime *runtime = getRuntimeCurThread(refers.env);
        JniEnv *env = refers.env;
        env->push_ref(runtime->stack, refers.glfm_callback);
        env->push_long(runtime->stack, (s64) (intptr_t) window);
        env->push_int(runtime->stack, touch);
        env->push_int(runtime->stack, phase);
        env->push_double(runtime->stack, x);
        env->push_double(runtime->stack, y);

        s32 ret = env->execute_method(refers._callback_touch, runtime);
        if (ret == RUNTIME_STATUS_ERROR) {
        } else if (ret == RUNTIME_STATUS_EXCEPTION) {
            env->print_exception(runtime);
        } else {
            return env->pop_int(runtime->stack);
        }
    }
    return 1;
}


void _callback_surface_resized(GLFMDisplay *window, s32 w, s32 h) {
    if (refers._callback_surface_resized) {
        Runtime *runtime = getRuntimeCurThread(refers.env);
        JniEnv *env = refers.env;
        env->push_ref(runtime->stack, refers.glfm_callback);
        env->push_long(runtime->stack, (s64) (intptr_t) window);
        env->push_int(runtime->stack, w);
        env->push_int(runtime->stack, h);

        s32 ret = env->execute_method(refers._callback_surface_resized, runtime);
        if (ret == RUNTIME_STATUS_ERROR) {
        } else if (ret == RUNTIME_STATUS_EXCEPTION) {
            env->print_exception(runtime);
        }
    }
}

void _callback_surface_destroyed(GLFMDisplay *window) {
    if (refers._callback_surface_destroyed) {
        Runtime *runtime = getRuntimeCurThread(refers.env);
        JniEnv *env = refers.env;
        env->push_ref(runtime->stack, refers.glfm_callback);
        env->push_long(runtime->stack, (s64) (intptr_t) window);

        s32 ret = env->execute_method(refers._callback_surface_destroyed, runtime);
        if (ret == RUNTIME_STATUS_ERROR) {
        } else if (ret == RUNTIME_STATUS_EXCEPTION) {
            env->print_exception(runtime);
        }
    }
}

void _callback_app_focus(GLFMDisplay *window, bool focus) {
    if (refers._callback_app_focus) {
        Runtime *runtime = getRuntimeCurThread(refers.env);
        JniEnv *env = refers.env;
        env->push_ref(runtime->stack, refers.glfm_callback);
        env->push_long(runtime->stack, (s64) (intptr_t) window);
        env->push_int(runtime->stack, focus);

        s32 ret = env->execute_method(refers._callback_app_focus, runtime);
        if (ret == RUNTIME_STATUS_ERROR) {
        } else if (ret == RUNTIME_STATUS_EXCEPTION) {
            env->print_exception(runtime);
        }
    }
}

void _callback_surface_created(GLFMDisplay *window, s32 w, s32 h) {
    gladLoadGLES2Loader(glfmGetProcAddress);
    if (refers._callback_surface_created) {
        Runtime *runtime = getRuntimeCurThread(refers.env);
        JniEnv *env = refers.env;
        env->push_ref(runtime->stack, refers.glfm_callback);
        env->push_long(runtime->stack, (s64) (intptr_t) window);
        env->push_int(runtime->stack, w);
        env->push_int(runtime->stack, h);

        s32 ret = env->execute_method(refers._callback_surface_created, runtime);
        if (ret == RUNTIME_STATUS_ERROR) {
        } else if (ret == RUNTIME_STATUS_EXCEPTION) {
            env->print_exception(runtime);
        }
    }
}

void
_callback_photo_picked(GLFMDisplay *window, s32 uid, const c8 *url, c8 *data, s32 length) {
    gladLoadGLES2Loader(glfmGetProcAddress);
    if (refers._callback_photo_picked) {
        Runtime *runtime = getRuntimeCurThread(refers.env);
        JniEnv *env = refers.env;
        Instance *jstr_url = createJavaString(runtime, url);
        if (url && !jstr_url) {
            fprintf(stderr, "GLFM photo callback: failed to allocate URL\n");
            return;
        }
        Instance *jarr = NULL;
        if (data) {
            // Array allocation may trigger GC before the callback arguments are pushed.
            env->push_ref(runtime->stack, jstr_url);
            jarr = env->jarray_create_by_type_index(runtime, length, DATATYPE_BYTE);
            env->pop_ref(runtime->stack);
            if (!jarr) {
                fprintf(stderr, "GLFM photo callback: failed to allocate %d bytes\n", length);
                return;
            }
            memcpy(jarray_body(jarr), data, length);
        }
        env->push_ref(runtime->stack, refers.glfm_callback);
        env->push_long(runtime->stack, (s64) (intptr_t) window);
        env->push_int(runtime->stack, uid);
        env->push_ref(runtime->stack, jstr_url);
        env->push_ref(runtime->stack, jarr);

        s32 ret = env->execute_method(refers._callback_photo_picked, runtime);
        if (ret == RUNTIME_STATUS_ERROR) {
        } else if (ret == RUNTIME_STATUS_EXCEPTION) {
            env->print_exception(runtime);
        }
    }
}

void _callback_notify(GLFMDisplay *window, const c8 *key, const c8 *val) {
    gladLoadGLES2Loader(glfmGetProcAddress);
    if (refers._callback_notify) {
        Runtime *runtime = getRuntimeCurThread(refers.env);
        JniEnv *env = refers.env;
        env->push_ref(runtime->stack, refers.glfm_callback);
        env->push_long(runtime->stack, (s64) (intptr_t) window);
        Instance *insKey = createJavaString(runtime, key);
        env->push_ref(runtime->stack, insKey);
        Instance *insVal = createJavaString(runtime, val);
        env->push_ref(runtime->stack, insVal);

        s32 ret = env->execute_method(refers._callback_notify, runtime);
        if (ret == RUNTIME_STATUS_ERROR) {
        } else if (ret == RUNTIME_STATUS_EXCEPTION) {
            env->print_exception(runtime);
        }
    }
}

void _callback_orientation_changed(GLFMDisplay *window, GLFMInterfaceOrientation orientation) {
    if (refers._callback_orientation_changed) {
        Runtime *runtime = getRuntimeCurThread(refers.env);
        JniEnv *env = refers.env;
        env->push_ref(runtime->stack, refers.glfm_callback);
        env->push_long(runtime->stack, (s64) (intptr_t) window);
        env->push_int(runtime->stack, orientation);

        s32 ret = env->execute_method(refers._callback_orientation_changed, runtime);
        if (ret == RUNTIME_STATUS_ERROR) {
        } else if (ret == RUNTIME_STATUS_EXCEPTION) {
            env->print_exception(runtime);
        }
    }
}

/* ==============================   jni glfm =================================*/

int org_mini_glfm_Glfm_glfmSetCallBack(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t)
            env->localvar_getLong_2slot(runtime->localvar, pos);
    pos += 2;
    refers.glfm_callback = env->localvar_getRefer(runtime->localvar, pos++);

    //this object not refered by jvm , so needs to hold by jni manaul
    if (refers.glfm_callback) env->instance_release_from_thread(refers.glfm_callback, runtime);
    //env->instance_hold_to_thread(refers.glfm_callback, runtime);
    env->garbage_refer_hold(runtime->jvm->collector, refers.glfm_callback);


    glfmSetRenderFunc(window, _callback_render);
    glfmSetKeyFunc(window, _callback_key);
    glfmSetCharFunc(window, _callback_character);
    glfmSetAppFocusFunc(window, _callback_app_focus);
    glfmSetTouchFunc(window, _callback_touch);
    glfmSetSurfaceErrorFunc(window, _callback_surface_error);
    glfmSetSurfaceCreatedFunc(window, _callback_surface_created);
    glfmSetSurfaceResizedFunc(window, _callback_surface_resized);
    glfmSetSurfaceDestroyedFunc(window, _callback_surface_destroyed);
    glfmSetMemoryWarningFunc(window, _callback_memory_warning);
    glfmSetKeyboardVisibilityChangedFunc(window, _callback_keyboard_visible);
    glfmSetPhotoPickedFunc(window, _callback_photo_picked);
    glfmSetNotifyFunc(window, _callback_notify);
    glfmSetOrientationChangedFunc(window, _callback_orientation_changed);


    Instance *jloader = clazz->jloader;
    c8 *name_s, *type_s;
    {
        name_s = "onKey";
        type_s = "(JIII)Z";
        Utf8String *name = env->utf8_create_part_c(name_s, 0, strlen(name_s));
        Utf8String *type = env->utf8_create_part_c(type_s, 0, strlen(type_s));
        refers._callback_key = env->find_methodInfo_by_name(refers.glfm_callback->mb.clazz->name,
                                                            name, type, jloader, runtime);
        env->utf8_destory(name);
        env->utf8_destory(type);
    }
    {
        name_s = "onCharacter";
        type_s = "(JLjava/lang/String;I)V";
        Utf8String *name = env->utf8_create_part_c(name_s, 0, strlen(name_s));
        Utf8String *type = env->utf8_create_part_c(type_s, 0, strlen(type_s));
        refers._callback_character = env->find_methodInfo_by_name(
                refers.glfm_callback->mb.clazz->name, name, type, jloader, runtime);
        env->utf8_destory(name);
        env->utf8_destory(type);
    }
    {
        name_s = "onKeyboardVisible";
        type_s = "(JZDDDD)V";
        Utf8String *name = env->utf8_create_part_c(name_s, 0, strlen(name_s));
        Utf8String *type = env->utf8_create_part_c(type_s, 0, strlen(type_s));
        refers._callback_keyboard_visible = env->find_methodInfo_by_name(
                refers.glfm_callback->mb.clazz->name, name, type, jloader, runtime);
        env->utf8_destory(name);
        env->utf8_destory(type);
    }
    {
        name_s = "onRender";//glfm changed :from mainloop to onRender
        type_s = "(J)V";
        Utf8String *name = env->utf8_create_part_c(name_s, 0, strlen(name_s));
        Utf8String *type = env->utf8_create_part_c(type_s, 0, strlen(type_s));
        refers._callback_render = env->find_methodInfo_by_name(
                refers.glfm_callback->mb.clazz->name, name, type, jloader, runtime);
        env->utf8_destory(name);
        env->utf8_destory(type);
    }
    {
        name_s = "onMemWarning";
        type_s = "(J)V";
        Utf8String *name = env->utf8_create_part_c(name_s, 0, strlen(name_s));
        Utf8String *type = env->utf8_create_part_c(type_s, 0, strlen(type_s));
        refers._callback_memory_warning = env->find_methodInfo_by_name(
                refers.glfm_callback->mb.clazz->name, name, type, jloader, runtime);
        env->utf8_destory(name);
        env->utf8_destory(type);
    }

    {
        name_s = "onTouch";
        type_s = "(JIIDD)Z";
        Utf8String *name = env->utf8_create_part_c(name_s, 0, strlen(name_s));
        Utf8String *type = env->utf8_create_part_c(type_s, 0, strlen(type_s));
        refers._callback_touch = env->find_methodInfo_by_name(refers.glfm_callback->mb.clazz->name,
                                                              name, type, jloader, runtime);
        env->utf8_destory(name);
        env->utf8_destory(type);
    }
    {

        name_s = "onSurfaceError";
        type_s = "(JLjava/lang/String;)V";
        Utf8String *name = env->utf8_create_part_c(name_s, 0, strlen(name_s));
        Utf8String *type = env->utf8_create_part_c(type_s, 0, strlen(type_s));
        refers._callback_surface_error = env->find_methodInfo_by_name(
                refers.glfm_callback->mb.clazz->name, name, type, jloader, runtime);
        env->utf8_destory(name);
        env->utf8_destory(type);
    }

    {
        name_s = "onSurfaceCreated";
        type_s = "(JII)V";
        Utf8String *name = env->utf8_create_part_c(name_s, 0, strlen(name_s));
        Utf8String *type = env->utf8_create_part_c(type_s, 0, strlen(type_s));
        refers._callback_surface_created = env->find_methodInfo_by_name(
                refers.glfm_callback->mb.clazz->name, name, type, jloader, runtime);
        env->utf8_destory(name);
        env->utf8_destory(type);
    }

    {
        name_s = "onSurfaceResize";
        type_s = "(JII)V";
        Utf8String *name = env->utf8_create_part_c(name_s, 0, strlen(name_s));
        Utf8String *type = env->utf8_create_part_c(type_s, 0, strlen(type_s));
        refers._callback_surface_resized = env->find_methodInfo_by_name(
                refers.glfm_callback->mb.clazz->name, name, type, jloader, runtime);
        env->utf8_destory(name);
        env->utf8_destory(type);
    }
    {
        name_s = "onSurfaceDestroyed";
        type_s = "(J)V";
        Utf8String *name = env->utf8_create_part_c(name_s, 0, strlen(name_s));
        Utf8String *type = env->utf8_create_part_c(type_s, 0, strlen(type_s));
        refers._callback_surface_destroyed = env->find_methodInfo_by_name(
                refers.glfm_callback->mb.clazz->name, name, type, jloader, runtime);
        env->utf8_destory(name);
        env->utf8_destory(type);
    }

    {
        name_s = "onAppFocus";
        type_s = "(JZ)V";
        Utf8String *name = env->utf8_create_part_c(name_s, 0, strlen(name_s));
        Utf8String *type = env->utf8_create_part_c(type_s, 0, strlen(type_s));
        refers._callback_app_focus = env->find_methodInfo_by_name(
                refers.glfm_callback->mb.clazz->name, name, type, jloader, runtime);
        env->utf8_destory(name);
        env->utf8_destory(type);
    }

    {
        name_s = "onPhotoPicked";
        type_s = "(JILjava/lang/String;[B)V";
        Utf8String *name = env->utf8_create_part_c(name_s, 0, strlen(name_s));
        Utf8String *type = env->utf8_create_part_c(type_s, 0, strlen(type_s));
        refers._callback_photo_picked = env->find_methodInfo_by_name(
                refers.glfm_callback->mb.clazz->name, name, type, jloader, runtime);
        env->utf8_destory(name);
        env->utf8_destory(type);
    }

    {
        name_s = "onNotify";
        type_s = "(JLjava/lang/String;Ljava/lang/String;)V";
        Utf8String *name = env->utf8_create_part_c(name_s, 0, strlen(name_s));
        Utf8String *type = env->utf8_create_part_c(type_s, 0, strlen(type_s));
        refers._callback_notify = env->find_methodInfo_by_name(
                refers.glfm_callback->mb.clazz->name, name, type, jloader, runtime);
        env->utf8_destory(name);
        env->utf8_destory(type);
    }

    {
        name_s = "onOrientationChanged";
        type_s = "(JI)V";
        Utf8String *name = env->utf8_create_part_c(name_s, 0, strlen(name_s));
        Utf8String *type = env->utf8_create_part_c(type_s, 0, strlen(type_s));
        refers._callback_orientation_changed = env->find_methodInfo_by_name(
                refers.glfm_callback->mb.clazz->name, name, type, jloader, runtime);
        env->utf8_destory(name);
        env->utf8_destory(type);
    }

    return 0;
}


int org_mini_glfm_Glfm_glfmSetDisplayConfig(Runtime *runtime, JClass *clazz) {//
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    pos += 2;
    s32 preferredAPI = env->localvar_getInt(runtime->localvar, pos++);
    s32 colorFormat = env->localvar_getInt(runtime->localvar, pos++);
    s32 depthFormat = env->localvar_getInt(runtime->localvar, pos++);
    s32 stencilFormat = env->localvar_getInt(runtime->localvar, pos++);
    s32 multisample = env->localvar_getInt(runtime->localvar, pos++);

    glfmSetDisplayConfig(window, preferredAPI, colorFormat, depthFormat, stencilFormat,
                         multisample);

    return 0;
}

int org_mini_glfm_Glfm_glfmSwapBuffers(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) ((intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos));
    pos += 2;
    glfmSwapBuffers(window);
    return 0;
}

int org_mini_glfm_Glfm_glfmIsHapticFeedbackSupported(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) ((intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos));
    pos += 2;
    s32 r = glfmIsHapticFeedbackSupported(window);
    env->push_int(runtime->stack, r);
    return 0;
}

int org_mini_glfm_Glfm_glfmPerformHapticFeedback(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) ((intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos));
    pos += 2;
    s32 style = env->localvar_getInt(runtime->localvar, pos++);
    glfmPerformHapticFeedback(window, style);
    return 0;
}

int org_mini_glfm_Glfm_glfmIsMetalSupported(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) ((intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos));
    pos += 2;
    s32 r = glfmIsMetalSupported(window);
    env->push_int(runtime->stack, r);
    return 0;
}

int org_mini_glfm_Glfm_glfmGetMetalView(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) ((intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos));
    pos += 2;
    s64 view = (s64) ((intptr_t) glfmGetMetalView(window));
    env->push_long(runtime->stack, view);
    return 0;
}

int org_mini_glfm_Glfm_glfmSetSupportedInterfaceOrientation(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    pos += 2;
    s32 allowedOrientations = env->localvar_getInt(runtime->localvar, pos++);
    glfmSetSupportedInterfaceOrientation(window, allowedOrientations);
    return 0;
}


int org_mini_glfm_Glfm_glfmGetInterfaceOrientation(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    pos += 2;
    env->push_int(runtime->stack, glfmGetInterfaceOrientation(window));
    return 0;
}

int org_mini_glfm_Glfm_glfmGetSupportedInterfaceOrientation(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    pos += 2;
    env->push_int(runtime->stack, glfmGetSupportedInterfaceOrientation(window));
    return 0;
}


int org_mini_glfm_Glfm_glfmSetMultitouchEnabled(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    pos += 2;
    s32 multitouchEnabled = env->localvar_getInt(runtime->localvar, pos++);
    glfmSetMultitouchEnabled(window, multitouchEnabled);
    return 0;
}


int org_mini_glfm_Glfm_glfmGetMultitouchEnabled(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    pos += 2;
    env->push_int(runtime->stack, glfmGetMultitouchEnabled(window));
    return 0;
}


int org_mini_glfm_Glfm_glfmGetDisplayWidth(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    s32 w, h;
    glfmGetDisplaySize(window, &w, &h);
    env->push_int(runtime->stack, w);
    return 0;
}

int org_mini_glfm_Glfm_glfmGetDisplayHeight(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    s32 w, h;
    glfmGetDisplaySize(window, &w, &h);
    env->push_int(runtime->stack, h);
    return 0;
}

int org_mini_glfm_Glfm_glfmGetDisplayScale(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    env->push_double(runtime->stack, glfmGetDisplayScale(window));
    return 0;
}

int org_mini_glfm_Glfm_glfmGetDisplayChromeInsets(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    pos += 2;
    Instance *r = env->localvar_getRefer(runtime->localvar, pos++);
    if (r != NULL && jarray_length(r) >= 4) {
        glfmGetDisplayChromeInsets(window, &((f64 *) jarray_body(r))[0], &((f64 *) jarray_body(r))[1],
                                   &((f64 *) jarray_body(r))[2], &((f64 *) jarray_body(r))[3]);
    }
    return 0;
}

int org_mini_glfm_Glfm_glfmGetDisplayChrome(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    env->push_int(runtime->stack, glfmGetDisplayChrome(window));
    return 0;
}


int org_mini_glfm_Glfm_glfmSetDisplayChrome(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    pos += 2;
    s32 uiChrome = env->localvar_getInt(runtime->localvar, pos++);
    glfmSetDisplayChrome(window, uiChrome);
    return 0;
}


int org_mini_glfm_Glfm_glfmGetRenderingAPI(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    pos += 2;
    env->push_int(runtime->stack, glfmGetRenderingAPI(window));
    return 0;
}


int org_mini_glfm_Glfm_glfmHasTouch(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    pos += 2;
    env->push_int(runtime->stack, glfmHasTouch(window));
    return 0;
}


int org_mini_glfm_Glfm_glfmSetMouseCursor(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    pos += 2;
    s32 mouseCursor = env->localvar_getInt(runtime->localvar, pos++);
    glfmSetMouseCursor(window, mouseCursor);
    return 0;
}


int org_mini_glfm_Glfm_glfmExtensionSupported(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    Instance *ext = env->localvar_getRefer(runtime->localvar, pos++);
    Utf8String *ustr = env->utf8_create();
    env->jstring_2_utf8(ext, ustr, runtime);
    env->push_int(runtime->stack, glfmExtensionSupported(env->utf8_cstr(ustr)));
    env->utf8_destory(ustr);
    return 0;
}


int org_mini_glfm_Glfm_glfmIsKeyboardVisible(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    env->push_int(runtime->stack, glfmIsKeyboardVisible(window));
    return 0;
}


int org_mini_glfm_Glfm_glfmSetKeyboardVisible(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    pos += 2;
    s32 visible = env->localvar_getInt(runtime->localvar, pos++);
    glfmSetKeyboardVisible(window, visible);
    return 0;
}


int org_mini_glfm_Glfm_glfmGetResRoot(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    Instance *jstr = createJavaString(runtime, glfmGetResRoot());
    env->push_ref(runtime->stack, jstr);
    return 0;
}

int org_mini_glfm_Glfm_glfmGetSaveRoot(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    Instance *jstr = createJavaString(runtime, glfmGetSaveRoot());
    env->push_ref(runtime->stack, jstr);
    return 0;
}

int org_mini_glfm_Glfm_glfmRequestDestroyApp(Runtime *runtime, JClass *clazz) {
    glfmRequestDestroyApp();
    return 0;
}

int org_mini_glfm_Glfm_getBundleId(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    Instance *jstr = createJavaString(runtime, glfmGetBundleId());
    env->push_ref(runtime->stack, jstr);
    return 0;
}

int org_mini_glfm_Glfm_glfmGetClipBoardContent(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    Instance *jstr = createJavaString(runtime, getClipBoardContent());
    env->push_ref(runtime->stack, jstr);
    return 0;
}

int org_mini_glfm_Glfm_glfmSetClipBoardContent(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    Instance *jstr = env->localvar_getRefer(runtime->localvar, 0);
    Utf8String *ustr = utf8_create();
    env->jstring_2_utf8(jstr, ustr, runtime);
    setClipBoardContent(utf8_cstr(ustr));
    utf8_destroy(ustr);
    return 0;
}

int org_mini_glfm_Glfm_glfmPickPhotoAlbum(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    pos += 2;
    s32 uid = env->localvar_getInt(runtime->localvar, pos++);
    s32 type = env->localvar_getInt(runtime->localvar, pos++);
    pickPhotoAlbum(window, uid, type);
    return 0;
}

int org_mini_glfm_Glfm_glfmPickPhotoCamera(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    pos += 2;
    s32 uid = env->localvar_getInt(runtime->localvar, pos++);
    s32 type = env->localvar_getInt(runtime->localvar, pos++);
    pickPhotoCamera(window, uid, type);
    return 0;
}

int org_mini_glfm_Glfm_glfmImageCrop(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    pos += 2;
    s32 uid = env->localvar_getInt(runtime->localvar, pos++);
    Instance *jstr = env->localvar_getRefer(runtime->localvar, pos++);
    Utf8String *ustr = utf8_create();
    env->jstring_2_utf8(jstr, ustr, runtime);
    s32 x = env->localvar_getInt(runtime->localvar, pos++);
    s32 y = env->localvar_getInt(runtime->localvar, pos++);
    s32 w = env->localvar_getInt(runtime->localvar, pos++);
    s32 h = env->localvar_getInt(runtime->localvar, pos++);
    imageCrop(window, uid, utf8_cstr(ustr), x, y, w, h);
    utf8_destroy(ustr);
    return 0;
}


int org_mini_glfm_Glfm_glfmPlayVideo(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    pos += 2;
    Instance *jstr = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *jstrMime = env->localvar_getRefer(runtime->localvar, pos++);
    Utf8String *ustr = env->utf8_create();
    Utf8String *ustrMime = env->utf8_create();
    env->jstring_2_utf8(jstr, ustr, runtime);
    env->jstring_2_utf8(jstrMime, ustrMime, runtime);
    void *panel = playVideo(window, env->utf8_cstr(ustr), env->utf8_cstr(ustrMime));
    env->utf8_destory(ustr);
    env->utf8_destory(ustrMime);
    env->push_long(runtime->stack, (s64) (intptr_t) panel);
    return 0;
}

int org_mini_glfm_Glfm_glfmStartVideo(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    pos += 2;
    void *panel = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    pos += 2;
    startVideo(window, panel);
    return 0;
}

int org_mini_glfm_Glfm_glfmPauseVideo(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    pos += 2;
    void *panel = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    pos += 2;
    pauseVideo(window, panel);
    return 0;
}

int org_mini_glfm_Glfm_glfmStopVideo(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    pos += 2;
    void *panel = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    pos += 2;
    stopVideo(window, panel);
    return 0;
}

int org_mini_glfm_Glfm_glfmOpenOtherApp(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    Instance *url = env->localvar_getRefer(runtime->localvar, pos);
    pos += 1;
    Instance *more = env->localvar_getRefer(runtime->localvar, pos);
    pos += 1;
    s32 detectAppInstalled = env->localvar_getInt(runtime->localvar, pos);
    s32 ret = openOtherApp(jarray_body(url), jarray_body(more), detectAppInstalled);
    env->push_int(runtime->stack, ret);
    return 0;
}


int org_mini_glfm_Glfm_glfmRemoteMethodCall(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    Instance *inJsonStr = env->localvar_getRefer(runtime->localvar, pos);
    pos += 1;
    Utf8String *outJsonStr = utf8_create();
#if defined(GLFM_PLATFORM_IOS) || defined(GLFM_PLATFORM_TVOS)
    // iOS may synchronously wait for the main queue (e.g. installedApps).
    // Let GC treat this native wait as stopped, or it can wait for this
    // thread while the main thread is itself parked for the same GC.
    env->jthread_block_enter(runtime);
#endif
    remoteMethodCall(jarray_body(inJsonStr), outJsonStr);
#if defined(GLFM_PLATFORM_IOS) || defined(GLFM_PLATFORM_TVOS)
    // Rejoin the VM before allocating a Java result or touching its stack.
    env->jthread_block_exit(runtime);
#endif
    env->push_ref(runtime->stack, createJavaString(runtime, utf8_cstr(outJsonStr)));
    utf8_destroy(outJsonStr);
    return 0;
}


int org_mini_glfm_Glfm_glfmBuyAppleProductById(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    pos += 2;
    Instance *inPIDStr = env->localvar_getRefer(runtime->localvar, pos);
    const c8 *cproductID = jarray_body(inPIDStr);
    pos += 1;
    Instance *inBase64HandleScriptStr = env->localvar_getRefer(runtime->localvar, pos);
    const c8 *cscript = jarray_body(inBase64HandleScriptStr);
    if (window && cproductID) {
        buyAppleProductById(window, cproductID, cscript);
    }
    return 0;
}

int org_mini_glfm_Glfm_glfmBuyAppleProductByIdWithOrder(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    pos += 2;
    Instance *inPIDStr = env->localvar_getRefer(runtime->localvar, pos);
    const c8 *cproductID = jarray_body(inPIDStr);
    pos += 1;
    Instance *inOrderUUIDStr = env->localvar_getRefer(runtime->localvar, pos);
    const c8 *corderUUID = jarray_body(inOrderUUIDStr);
    pos += 1;
    Instance *inBase64HandleScriptStr = env->localvar_getRefer(runtime->localvar, pos);
    const c8 *cscript = jarray_body(inBase64HandleScriptStr);
    if (window && cproductID) {
        buyAppleProductByIdWithOrder(window, cproductID, corderUUID, cscript);
    }
    return 0;
}

/* ==============================   jni screen control =================================*/

int org_mini_glfm_Glfm_glfmSetScreenSaverEnabled(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    pos += 2;
    s32 enabled = env->localvar_getInt(runtime->localvar, pos++);
    glfmSetScreenSaverEnabled(window, enabled);
    return 0;
}

int org_mini_glfm_Glfm_glfmIsScreenSaverEnabled(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    pos += 2;
#if defined(GLFM_PLATFORM_IOS) || defined(GLFM_PLATFORM_TVOS)
    // This iOS getter can also synchronously wait for the main queue.
    env->jthread_block_enter(runtime);
#endif
    s32 result = glfmIsScreenSaverEnabled(window);
#if defined(GLFM_PLATFORM_IOS) || defined(GLFM_PLATFORM_TVOS)
    env->jthread_block_exit(runtime);
#endif
    env->push_int(runtime->stack, result);
    return 0;
}

int org_mini_glfm_Glfm_glfmSetScreenBrightness(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    pos += 2;
    Int2Float brightness;
    brightness.i = env->localvar_getInt(runtime->localvar, pos++);
    glfmSetScreenBrightness(window, brightness.f);
    return 0;
}

int org_mini_glfm_Glfm_glfmGetScreenBrightness(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    GLFMDisplay *window = (__refer) (intptr_t) env->localvar_getLong_2slot(runtime->localvar, pos);
    pos += 2;
#if defined(GLFM_PLATFORM_IOS) || defined(GLFM_PLATFORM_TVOS)
    // This iOS getter can also synchronously wait for the main queue.
    env->jthread_block_enter(runtime);
#endif
    float result = glfmGetScreenBrightness(window);
#if defined(GLFM_PLATFORM_IOS) || defined(GLFM_PLATFORM_TVOS)
    env->jthread_block_exit(runtime);
#endif
    env->push_float(runtime->stack, result);
    return 0;
}

/* ==============================   jni utils =================================*/

int org_mini_glfm_utils_Gutil_f2b(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *farr = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *barr = env->localvar_getRefer(runtime->localvar, pos++);
    if (jarray_length(farr) == jarray_length(barr) * 4) {
        memcpy(jarray_body(barr), jarray_body(farr), jarray_length(barr));
    }
    env->push_ref(runtime->stack, barr);
    return 0;
}

void vec_add(Instance *ra, Instance *aa, Instance *ba) {
    GLfloat *r = (GLfloat *) jarray_body(ra);
    GLfloat *a = (GLfloat *) jarray_body(aa);
    GLfloat *b = (GLfloat *) jarray_body(ba);
    int i;
    for (i = 0; i < jarray_length(ra); ++i)
        r[i] = a[i] + b[i];
}

int org_mini_glfm_utils_Gutil_vec_add(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *ra = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *aa = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *ba = env->localvar_getRefer(runtime->localvar, pos++);
    vec_add(ra, aa, ba);
    env->push_ref(runtime->stack, ra);
    return 0;
}

void vec_sub(Instance *ra, Instance *aa, Instance *ba) {
    GLfloat *r = (GLfloat *) jarray_body(ra);
    GLfloat *a = (GLfloat *) jarray_body(aa);
    GLfloat *b = (GLfloat *) jarray_body(ba);
    int i;
    for (i = 0; i < jarray_length(ra); ++i)
        r[i] = a[i] - b[i];
}

int org_mini_glfm_utils_Gutil_vec_sub(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *ra = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *aa = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *ba = env->localvar_getRefer(runtime->localvar, pos++);
    vec_sub(ra, aa, ba);
    env->push_ref(runtime->stack, ra);
    return 0;
}

float vec_mul_inner(Instance *aa, Instance *ba) {
    int i;
    float r = 0;
    GLfloat *a = (GLfloat *) jarray_body(aa);
    GLfloat *b = (GLfloat *) jarray_body(ba);
    for (i = 0; i < jarray_length(aa); ++i)
        r += a[i] * b[i];
    return r;
}

int org_mini_glfm_utils_Gutil_vec_mul_inner(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *aa = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *ba = env->localvar_getRefer(runtime->localvar, pos++);
    float r = vec_mul_inner(aa, ba);
    env->push_float(runtime->stack, r);
    return 0;
}

void vec_scale(Instance *ra, Instance *aa, float f) {
    GLfloat *r = (GLfloat *) jarray_body(ra);
    GLfloat *a = (GLfloat *) jarray_body(aa);
    int i;
    for (i = 0; i < jarray_length(ra); ++i)
        r[i] = a[i] * f;
}

int org_mini_glfm_utils_Gutil_vec_scale(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *ra = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *aa = env->localvar_getRefer(runtime->localvar, pos++);
    Int2Float f;
    f.i = env->localvar_getInt(runtime->localvar, pos++);
    vec_scale(ra, aa, f.f);
    env->push_ref(runtime->stack, ra);
    return 0;
}

float vec_len(Instance *ra) {
    return (float) sqrt(vec_mul_inner(ra, ra));
}

int org_mini_glfm_utils_Gutil_vec_len(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *ra = env->localvar_getRefer(runtime->localvar, pos++);
    float f = vec_len(ra);
    env->push_float(runtime->stack, f);
    return 0;
}

int org_mini_glfm_utils_Gutil_vec_normal(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *ra = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *aa = env->localvar_getRefer(runtime->localvar, pos++);
    float k = 1.f / vec_len(aa);
    vec_scale(ra, aa, k);
    env->push_ref(runtime->stack, ra);
    return 0;
}

int org_mini_glfm_utils_Gutil_vec_reflect(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *ra = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *aa = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *ba = env->localvar_getRefer(runtime->localvar, pos++);
    GLfloat *r = (GLfloat *) jarray_body(ra);
    GLfloat *a = (GLfloat *) jarray_body(aa);
    GLfloat *b = (GLfloat *) jarray_body(ba);
    float p = 2.f * vec_mul_inner(aa, ba);
    int i;
    for (i = 0; i < 4; ++i)
        r[i] = a[i] - p * b[i];
    env->push_ref(runtime->stack, ra);
    return 0;
}

int org_mini_glfw_utils_Gutil_vec4_slerp(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *ra = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *aa = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *ba = env->localvar_getRefer(runtime->localvar, pos++);
    Int2Float i2f;
    i2f.i = env->localvar_getInt(runtime->localvar, pos++);
    GLfloat *r = (GLfloat *) jarray_body(ra);
    GLfloat *a = (GLfloat *) jarray_body(aa);
    GLfloat *b = (GLfloat *) jarray_body(ba);
    vec4_slerp(r, a, b, i2f.f);
    env->push_ref(runtime->stack, ra);
    return 0;
}

int org_mini_glfw_utils_Gutil_vec4_from_mat4x4(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *ra = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *aa = env->localvar_getRefer(runtime->localvar, pos++);
    GLfloat *r = (GLfloat *) jarray_body(ra);
    GLfloat *a = (GLfloat *) jarray_body(aa);
    quat_from_mat4x4(r, a);
    env->push_ref(runtime->stack, ra);
    return 0;
}

int org_mini_glfm_utils_Gutil_vec_mul_cross(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *ra = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *aa = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *ba = env->localvar_getRefer(runtime->localvar, pos++);
    GLfloat *r = (GLfloat *) jarray_body(ra);
    GLfloat *a = (GLfloat *) jarray_body(aa);
    GLfloat *b = (GLfloat *) jarray_body(ba);
    r[0] = a[1] * b[2] - a[2] * b[1];
    r[1] = a[2] * b[0] - a[0] * b[2];
    r[2] = a[0] * b[1] - a[1] * b[0];
    if (jarray_length(ra) > 3)r[3] = 1.f;
    env->push_ref(runtime->stack, ra);
    return 0;
}

int org_mini_glfm_utils_Gutil_mat4x4_identity(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *r = env->localvar_getRefer(runtime->localvar, pos++);
    mat4x4_identity((vec4 *) jarray_body(r));
    env->push_ref(runtime->stack, r);
    return 0;
}

int org_mini_glfm_utils_Gutil_mat4x4_dup(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *r = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *m1 = env->localvar_getRefer(runtime->localvar, pos++);
    mat4x4_dup((vec4 *) jarray_body(r), (vec4 *) jarray_body(m1));
    env->push_ref(runtime->stack, r);
    return 0;
}

int org_mini_glfm_utils_Gutil_mat4x4_row(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *r = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *m1 = env->localvar_getRefer(runtime->localvar, pos++);
    int row = env->localvar_getInt(runtime->localvar, pos++);
    mat4x4_row((GLfloat *) jarray_body(r), (vec4 *) jarray_body(m1), row);
    env->push_ref(runtime->stack, r);
    return 0;
}

int org_mini_glfm_utils_Gutil_mat4x4_col(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *r = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *m1 = env->localvar_getRefer(runtime->localvar, pos++);
    int col = env->localvar_getInt(runtime->localvar, pos++);
    mat4x4_col((GLfloat *) jarray_body(r), (vec4 *) jarray_body(m1), col);
    env->push_ref(runtime->stack, r);
    return 0;
}

int org_mini_glfm_utils_Gutil_mat4x4_transpose(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *r = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *m1 = env->localvar_getRefer(runtime->localvar, pos++);
    mat4x4_transpose((vec4 *) jarray_body(r), (vec4 *) jarray_body(m1));
    env->push_ref(runtime->stack, r);
    return 0;
}

int org_mini_glfm_utils_Gutil_mat4x4_add(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *r = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *m1 = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *m2 = env->localvar_getRefer(runtime->localvar, pos++);
    mat4x4_add((vec4 *) jarray_body(r), (vec4 *) jarray_body(m1), (vec4 *) jarray_body(m2));
    env->push_ref(runtime->stack, r);
    return 0;
}

int org_mini_glfm_utils_Gutil_mat4x4_sub(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *r = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *m1 = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *m2 = env->localvar_getRefer(runtime->localvar, pos++);
    mat4x4_sub((vec4 *) jarray_body(r), (vec4 *) jarray_body(m1), (vec4 *) jarray_body(m2));
    env->push_ref(runtime->stack, r);
    return 0;
}

int org_mini_glfm_utils_Gutil_mat4x4_mul(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *r = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *m1 = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *m2 = env->localvar_getRefer(runtime->localvar, pos++);
    mat4x4_mul((vec4 *) jarray_body(r), (vec4 *) jarray_body(m1), (vec4 *) jarray_body(m2));
    env->push_ref(runtime->stack, r);
    return 0;
}

int org_mini_glfm_utils_Gutil_mat4x4_mul_vec4(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *r = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *m1 = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *m2 = env->localvar_getRefer(runtime->localvar, pos++);
    mat4x4_mul_vec4((GLfloat *) jarray_body(r), (vec4 *) jarray_body(m1), (GLfloat *) jarray_body(m2));
    env->push_ref(runtime->stack, r);
    return 0;
}

int org_mini_glfm_utils_Gutil_mat4x4_from_vec3_mul_outer(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *r = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *m1 = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *m2 = env->localvar_getRefer(runtime->localvar, pos++);
    mat4x4_from_vec3_mul_outer((vec4 *) jarray_body(r), (GLfloat *) jarray_body(m1),
                               (GLfloat *) jarray_body(m2));
    env->push_ref(runtime->stack, r);
    return 0;
}

int org_mini_glfm_utils_Gutil_mat4x4_translate(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *r = env->localvar_getRefer(runtime->localvar, pos++);
    Int2Float x, y, z;
    x.i = env->localvar_getInt(runtime->localvar, pos++);
    y.i = env->localvar_getInt(runtime->localvar, pos++);
    z.i = env->localvar_getInt(runtime->localvar, pos++);
    mat4x4_translate((vec4 *) jarray_body(r), x.f, y.f, z.f);
    env->push_ref(runtime->stack, r);
    return 0;
}

int org_mini_glfm_utils_Gutil_mat4x4_translate_in_place(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *r = env->localvar_getRefer(runtime->localvar, pos++);
    Int2Float x, y, z;
    x.i = env->localvar_getInt(runtime->localvar, pos++);
    y.i = env->localvar_getInt(runtime->localvar, pos++);
    z.i = env->localvar_getInt(runtime->localvar, pos++);
    mat4x4_translate_in_place((vec4 *) jarray_body(r), x.f, y.f, z.f);
    env->push_ref(runtime->stack, r);
    return 0;
}

int org_mini_glfm_utils_Gutil_mat4x4_scale(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *r = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *m1 = env->localvar_getRefer(runtime->localvar, pos++);
    Int2Float f;
    f.i = env->localvar_getInt(runtime->localvar, pos++);
    mat4x4_scale((vec4 *) jarray_body(r), (vec4 *) jarray_body(m1), f.f);
    env->push_ref(runtime->stack, r);
    return 0;
}

int org_mini_glfm_utils_Gutil_mat4x4_scale_aniso(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *r = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *m1 = env->localvar_getRefer(runtime->localvar, pos++);
    Int2Float x, y, z;
    x.i = env->localvar_getInt(runtime->localvar, pos++);
    y.i = env->localvar_getInt(runtime->localvar, pos++);
    z.i = env->localvar_getInt(runtime->localvar, pos++);
    mat4x4_scale_aniso((vec4 *) jarray_body(r), (vec4 *) jarray_body(m1), x.f, y.f, z.f);
    env->push_ref(runtime->stack, r);
    return 0;
}

int org_mini_glfm_utils_Gutil_mat4x4_rotate(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *r = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *m1 = env->localvar_getRefer(runtime->localvar, pos++);
    Int2Float x, y, z, a;
    x.i = env->localvar_getInt(runtime->localvar, pos++);
    y.i = env->localvar_getInt(runtime->localvar, pos++);
    z.i = env->localvar_getInt(runtime->localvar, pos++);
    a.i = env->localvar_getInt(runtime->localvar, pos++);
    mat4x4_rotate((vec4 *) jarray_body(r), (vec4 *) jarray_body(m1), x.f, y.f, z.f, a.f);
    env->push_ref(runtime->stack, r);
    return 0;
}

int org_mini_glfm_utils_Gutil_mat4x4_rotateX(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *r = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *m1 = env->localvar_getRefer(runtime->localvar, pos++);
    Int2Float f;
    f.i = env->localvar_getInt(runtime->localvar, pos++);
    mat4x4_rotate_X((vec4 *) jarray_body(r), (vec4 *) jarray_body(m1), f.f);
    env->push_ref(runtime->stack, r);
    return 0;
}

int org_mini_glfm_utils_Gutil_mat4x4_rotateY(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *r = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *m1 = env->localvar_getRefer(runtime->localvar, pos++);
    Int2Float f;
    f.i = env->localvar_getInt(runtime->localvar, pos++);
    mat4x4_rotate_Y((vec4 *) jarray_body(r), (vec4 *) jarray_body(m1), f.f);
    env->push_ref(runtime->stack, r);
    return 0;
}

int org_mini_glfm_utils_Gutil_mat4x4_rotateZ(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *r = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *m1 = env->localvar_getRefer(runtime->localvar, pos++);
    Int2Float f;
    f.i = env->localvar_getInt(runtime->localvar, pos++);
    mat4x4_rotate_Z((vec4 *) jarray_body(r), (vec4 *) jarray_body(m1), f.f);
    env->push_ref(runtime->stack, r);
    return 0;
}

int org_mini_glfm_utils_Gutil_mat4x4_invert(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *r = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *m1 = env->localvar_getRefer(runtime->localvar, pos++);
    mat4x4_invert((vec4 *) jarray_body(r), (vec4 *) jarray_body(m1));
    env->push_ref(runtime->stack, r);
    return 0;
}

int org_mini_glfm_utils_Gutil_mat4x4_orthonormalize(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *r = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *m1 = env->localvar_getRefer(runtime->localvar, pos++);
    mat4x4_orthonormalize((vec4 *) jarray_body(r), (vec4 *) jarray_body(m1));
    env->push_ref(runtime->stack, r);
    return 0;
}

int org_mini_glfm_utils_Gutil_mat4x4_ortho(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *ra = env->localvar_getRefer(runtime->localvar, pos++);
    Int2Float l, r, b, t, n, f;
    l.i = env->localvar_getInt(runtime->localvar, pos++);
    r.i = env->localvar_getInt(runtime->localvar, pos++);
    b.i = env->localvar_getInt(runtime->localvar, pos++);
    t.i = env->localvar_getInt(runtime->localvar, pos++);
    n.i = env->localvar_getInt(runtime->localvar, pos++);
    f.i = env->localvar_getInt(runtime->localvar, pos++);
    mat4x4_ortho((vec4 *) jarray_body(ra), l.f, r.f, b.f, t.f, n.f, f.f);
    env->push_ref(runtime->stack, ra);
    return 0;
}

int org_mini_glfm_utils_Gutil_mat4x4_frustum(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *ra = env->localvar_getRefer(runtime->localvar, pos++);
    Int2Float l, r, b, t, n, f;
    l.i = env->localvar_getInt(runtime->localvar, pos++);
    r.i = env->localvar_getInt(runtime->localvar, pos++);
    b.i = env->localvar_getInt(runtime->localvar, pos++);
    t.i = env->localvar_getInt(runtime->localvar, pos++);
    n.i = env->localvar_getInt(runtime->localvar, pos++);
    f.i = env->localvar_getInt(runtime->localvar, pos++);
    mat4x4_frustum((vec4 *) jarray_body(ra), l.f, r.f, b.f, t.f, n.f, f.f);
    env->push_ref(runtime->stack, ra);
    return 0;
}

int org_mini_glfm_utils_Gutil_mat4x4_perspective(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *r = env->localvar_getRefer(runtime->localvar, pos++);
    Int2Float y_fov, aspect, n, f;
    y_fov.i = env->localvar_getInt(runtime->localvar, pos++);
    aspect.i = env->localvar_getInt(runtime->localvar, pos++);
    n.i = env->localvar_getInt(runtime->localvar, pos++);
    f.i = env->localvar_getInt(runtime->localvar, pos++);
    mat4x4_perspective((vec4 *) jarray_body(r), y_fov.f, aspect.f, n.f, f.f);
    env->push_ref(runtime->stack, r);
    return 0;
}

int org_mini_glfm_utils_Gutil_mat4x4_look_at(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *r = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *vec3_eye = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *vec3_center = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *vec3_up = env->localvar_getRefer(runtime->localvar, pos++);
    mat4x4_look_at((vec4 *) jarray_body(r), (float *) jarray_body(vec3_eye),
                   (float *) jarray_body(vec3_center),
                   (float *) jarray_body(vec3_up));
    env->push_ref(runtime->stack, r);
    return 0;
}

int org_mini_glfm_utils_Gutil_mat4x4_trans_rotate_scale(Runtime *runtime, JClass *clazz) {
    JniEnv *env = runtime->jnienv;
    int pos = 0;
    Instance *r = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *vec3_trans = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *vec4_rotate = env->localvar_getRefer(runtime->localvar, pos++);
    Instance *vec3_scale = env->localvar_getRefer(runtime->localvar, pos++);
    mat4x4_trans_rotate_scale((vec4 *) jarray_body(r), (float *) jarray_body(vec3_trans),
                              (float *) jarray_body(vec4_rotate),
                              (float *) jarray_body(vec3_scale));
    env->push_ref(runtime->stack, r);
    return 0;
}


static inline u8 gutil_clamp_u8(s32 value) {
    if (value <= 0) return 0;
    if (value >= 0xff) return 0xff;
    return (u8) value;
}

static inline u8 gutil_apply_global_alpha(u8 alpha, f32 globalAlpha) {
    if (globalAlpha <= 0.f) return 0;
    if (globalAlpha >= 1.f) return alpha;
    return gutil_clamp_u8((s32) (alpha * globalAlpha + 0.5f));
}

static inline void gutil_blend_straight_bgra(u8 *dst, u8 srcB, u8 srcG, u8 srcR, u8 srcA) {
    if (srcA == 0) {
        return;
    }
    if (srcA == 0xff) {
        dst[0] = srcB;
        dst[1] = srcG;
        dst[2] = srcR;
        dst[3] = 0xff;
        return;
    }

    s32 dstA = dst[3] & 0xff;
    if (dstA == 0) {
        dst[0] = srcB;
        dst[1] = srcG;
        dst[2] = srcR;
        dst[3] = srcA;
        return;
    }

    s32 invSrcA = 0xff - srcA;
    s32 outA = srcA + ((dstA * invSrcA + 0x7f) / 0xff);
    s32 outPremulB = srcB * srcA + (((dst[0] & 0xff) * dstA * invSrcA) + 0x7f) / 0xff;
    s32 outPremulG = srcG * srcA + (((dst[1] & 0xff) * dstA * invSrcA) + 0x7f) / 0xff;
    s32 outPremulR = srcR * srcA + (((dst[2] & 0xff) * dstA * invSrcA) + 0x7f) / 0xff;

    dst[0] = gutil_clamp_u8((outPremulB + (outA >> 1)) / outA);
    dst[1] = gutil_clamp_u8((outPremulG + (outA >> 1)) / outA);
    dst[2] = gutil_clamp_u8((outPremulR + (outA >> 1)) / outA);
    dst[3] = (u8) outA;
}

s32 org_mini_glfm_utils_Gutil_img_fill(Runtime *runtime, JClass *clazz) {
    static const s32 BYTES_PER_PIXEL = 4;
    s32 pos = 0;
    Instance *canvasArr = localvar_getRefer(runtime->localvar, pos++);// byte array
    if (!canvasArr)return 0;
    u8 *canvas = (u8 *) jarray_body(canvasArr);
    s32 ioffset = localvar_getInt(runtime->localvar, pos++);
    s32 ilen = localvar_getInt(runtime->localvar, pos++);
    if (ioffset < 0)ioffset = 0;
    if (ioffset + ilen > jarray_length(canvasArr) / BYTES_PER_PIXEL)ilen = jarray_length(canvasArr) / BYTES_PER_PIXEL - ioffset;
    s32 offset = ioffset * BYTES_PER_PIXEL;
    s32 len = ilen * BYTES_PER_PIXEL;
    Int2Float argb;//argb.c3--a  argb.c2--b   argb.c1--g  argb.c0--r
    argb.i = localvar_getInt(runtime->localvar, pos++);

    if (jarray_length(canvasArr) < offset || len == 0 || argb.c3 == 0) {
        //
    } else {
        u8 a = argb.c3;
        u8 b = argb.c2;
        u8 g = argb.c1;
        u8 r = argb.c0;
        //
        s32 i, imax;
        if (a == 0) {
            //do nothing
        } else if (a == 0xff) {//alpha = 1.0
            Int2Float color;
            color.c3 = a;
            color.c2 = r;
            color.c1 = g;
            color.c0 = b;
            s32 *icanvas = (s32 *) canvas;
            for (i = ioffset, imax = ioffset + ilen; i < imax; i++)icanvas[i] = color.i;
        } else {
            for (i = offset, imax = offset + len; i < imax; i += BYTES_PER_PIXEL) {
                gutil_blend_straight_bgra(canvas + i, b, g, r, a);
            }
        }
    }
    return 0;
}

typedef struct Point2d {
    f32 x;
    f32 y;
} Point2d;

typedef struct Bound2d {
    s32 x;
    s32 y;
    s32 w;
    s32 h;
} Bound2d;

typedef struct Box2d {
    s32 x1;
    s32 y1;
    s32 x2;
    s32 y2;
} Box2d;

static void gutil_img_draw_source_bounds(s32 imgWidth, s32 imgHeight, Bound2d clip,
                                          f32 M00, f32 M01, f32 M02,
                                          f32 M10, f32 M11, f32 M12,
                                          s32 *srcX0, s32 *srcY0, s32 *srcX1, s32 *srcY1) {
    *srcX0 = 0;
    *srcY0 = 0;
    *srcX1 = imgWidth;
    *srcY1 = imgHeight;

    f64 det = (f64) M00 * M11 - (f64) M01 * M10;
    if (!isfinite(det) || fabs(det) < 1.0e-12 ||
        !isfinite(M00) || !isfinite(M01) || !isfinite(M02) ||
        !isfinite(M10) || !isfinite(M11) || !isfinite(M12)) {
        return;
    }

    f64 xPixelOffset = M00 < -0.0f ? M00 :
                       (M00 == 0.0f && M01 < -0.0f ? M01 : 0.0f);
    f64 yPixelOffset = M10 < -0.0f ? M10 :
                       (M10 == 0.0f && M11 < -0.0f ? M11 : 0.0f);
    f64 tx = (f64) M02 + xPixelOffset;
    f64 ty = (f64) M12 + yPixelOffset;
    f64 dstX[4] = {(f64) clip.x - 1.0, (f64) clip.x + clip.w,
                   (f64) clip.x - 1.0, (f64) clip.x + clip.w};
    f64 dstY[4] = {(f64) clip.y - 1.0, (f64) clip.y - 1.0,
                   (f64) clip.y + clip.h, (f64) clip.y + clip.h};
    f64 minX = 0.0, maxX = 0.0, minY = 0.0, maxY = 0.0;
    s32 i;
    for (i = 0; i < 4; i++) {
        f64 dx = dstX[i] - tx;
        f64 dy = dstY[i] - ty;
        f64 sx = (dx * M11 - dy * M01) / det;
        f64 sy = (dy * M00 - dx * M10) / det;
        if (!isfinite(sx) || !isfinite(sy)) {
            return;
        }
        if (i == 0 || sx < minX) minX = sx;
        if (i == 0 || sx > maxX) maxX = sx;
        if (i == 0 || sy < minY) minY = sy;
        if (i == 0 || sy > maxY) maxY = sy;
    }

    if (maxX < 0.0 || minX >= imgWidth || maxY < 0.0 || minY >= imgHeight) {
        *srcX0 = *srcX1 = 0;
        *srcY0 = *srcY1 = 0;
        return;
    }

    // Expand the inverse clip by a pixel so rounding at transformed edges
    // cannot omit a source pixel that the original forward scan would draw.
    *srcX0 = minX <= 1.0 ? 0 : (s32) (floor(minX) - 1.0);
    *srcY0 = minY <= 1.0 ? 0 : (s32) (floor(minY) - 1.0);
    *srcX1 = maxX >= (f64) imgWidth - 2.0 ? imgWidth : (s32) (ceil(maxX) + 2.0);
    *srcY1 = maxY >= (f64) imgHeight - 2.0 ? imgHeight : (s32) (ceil(maxY) + 2.0);
}

s32 org_mini_glfm_utils_Gutil_img_draw(Runtime *runtime, JClass *clazz) {
    static const s32 CELL_BYTES = 4;
    JniEnv *env = runtime->jnienv;
    s32 pos = 0;
    Instance *canvasArr = localvar_getRefer(runtime->localvar, pos++);
    s32 canvasWidth = localvar_getInt(runtime->localvar, pos++);
    Instance *imgArr = localvar_getRefer(runtime->localvar, pos++);
    s32 imgWidth = localvar_getInt(runtime->localvar, pos++);
    Bound2d clip;
    clip.x = localvar_getInt(runtime->localvar, pos++);
    clip.y = localvar_getInt(runtime->localvar, pos++);
    clip.w = localvar_getInt(runtime->localvar, pos++);
    clip.h = localvar_getInt(runtime->localvar, pos++);

    Int2Float i2f;
    i2f.i = localvar_getInt(runtime->localvar, pos++);
    f32 M00 = i2f.f;
    i2f.i = localvar_getInt(runtime->localvar, pos++);
    f32 M01 = i2f.f;
    i2f.i = localvar_getInt(runtime->localvar, pos++);
    f32 M02 = i2f.f;
    i2f.i = localvar_getInt(runtime->localvar, pos++);
    f32 M10 = i2f.f;
    i2f.i = localvar_getInt(runtime->localvar, pos++);
    f32 M11 = i2f.f;
    i2f.i = localvar_getInt(runtime->localvar, pos++);
    f32 M12 = i2f.f;

    i2f.i = localvar_getInt(runtime->localvar, pos++);
    f32 alpha = i2f.f;
    s32 isBitmapFontDraw = localvar_getInt(runtime->localvar, pos++);
    Int2Float fontRGB;
    fontRGB.i = localvar_getInt(runtime->localvar, pos++);

//    u8 a = fontRGB.c3;
//    u8 b = fontRGB.c2;
//    u8 g = fontRGB.c1;
//    u8 r = fontRGB.c0;

    s32 process = 0;
    if (!canvasArr || !imgArr || alpha == 0.f || canvasWidth == 0 || imgWidth == 0 || clip.w == 0 || clip.h == 0) {
        //do nothing
    } else {
        u8 *canvas = (u8 *) jarray_body(canvasArr);
        u8 *img = (u8 *) jarray_body(imgArr);
        s32 canvasHeight = jarray_length(canvasArr) / CELL_BYTES / canvasWidth;
        s32 imgHeight = jarray_length(imgArr) / CELL_BYTES / imgWidth;

        //fix clip in canvas range
        if (clip.x < 0)clip.x = 0;
        if (clip.y < 0)clip.y = 0;
        if (clip.x + clip.w > canvasWidth)clip.w = canvasWidth - clip.x;
        if (clip.y + clip.h > canvasHeight)clip.h = canvasHeight - clip.y;

        //effecient draw , only loop in clip rectange
        if (M00 == 1.0f && M11 == 1.0f && M01 == 0.0f && M10 == 0.0f) {//no scale , no rotate
            Bound2d translatedImg;
            translatedImg.x = M02;
            translatedImg.y = M12;
            translatedImg.w = imgWidth;
            translatedImg.h = imgHeight;

            //calc clip and image intersection
            Box2d intersection;
            intersection.x1 = clip.x > translatedImg.x ? clip.x : translatedImg.x;
            intersection.y1 = clip.y > translatedImg.y ? clip.y : translatedImg.y;
            intersection.x2 = clip.x + clip.w < translatedImg.x + translatedImg.w ? clip.x + clip.w : translatedImg.x + translatedImg.w;
            intersection.y2 = clip.y + clip.h < translatedImg.y + translatedImg.h ? clip.y + clip.h : translatedImg.y + translatedImg.h;

            if (intersection.x1 > canvasWidth || intersection.x2 < 0 || intersection.y1 > canvasHeight || intersection.y2 < 0) {
                //do nothing
                process = 1;
            } else {
                //calc area to draw in image
                Box2d imgArea;
                imgArea.x1 = intersection.x1 - M02;
                imgArea.x2 = intersection.x2 - M02;
                imgArea.y1 = intersection.y1 - M12;
                imgArea.y2 = intersection.y2 - M12;

                s32 imgRowBytes = imgWidth * CELL_BYTES;
                s32 cvsRowBytes = canvasWidth * CELL_BYTES;

                s32 imgy, canvasy;
                for (imgy = imgArea.y1, canvasy = intersection.y1; imgy < imgArea.y2; imgy++, canvasy++) {
                    s32 imgRowByteStart = imgy * imgRowBytes;
                    s32 cvsRowByteStart = canvasy * cvsRowBytes;
                    s32 imgx, canvasx;
                    for (imgx = imgArea.x1, canvasx = intersection.x1; imgx < imgArea.x2; imgx++, canvasx++) {
                        s32 imgColByteStart = imgRowByteStart + imgx * CELL_BYTES;
                        u8 b, g, r;
                        u8 srcA = gutil_apply_global_alpha(img[imgColByteStart + 3], alpha);
                        if (srcA == 0) {
                            continue;
                        }

                        if (isBitmapFontDraw) {
                            b = fontRGB.c2;
                            g = fontRGB.c1;
                            r = fontRGB.c0;
                        } else {
                            b = img[imgColByteStart + 0];
                            g = img[imgColByteStart + 1];
                            r = img[imgColByteStart + 2];
                        }
                        s32 cvsColByteStart = cvsRowByteStart + canvasx * CELL_BYTES;
                        gutil_blend_straight_bgra(canvas + cvsColByteStart, b, g, r, srcA);
                    }
                }
                process = 1;
            }
        }

        //translate , rotate , scale draw, loop full image
        if (!process) {
            u8 *canvas = (u8 *) jarray_body(canvasArr);

            s32 imgRowBytes = imgWidth * CELL_BYTES;
            s32 cvsRowBytes = canvasWidth * CELL_BYTES;
            s32 srcX0, srcY0, srcX1, srcY1;
            s32 imgy, imgx;
            gutil_img_draw_source_bounds(imgWidth, imgHeight, clip,
                                         M00, M01, M02, M10, M11, M12,
                                         &srcX0, &srcY0, &srcX1, &srcY1);
            // Pixel-center compensation for reflected axes. For quarter-turn
            // rotations the negative coefficient may be in a shear term
            // (M01/M10), not the scale term.
            f32 xPixelOffset = M00 < -0.0f ? M00 :
                               (M00 == 0.0f && M01 < -0.0f ? M01 : 0.0f);
            f32 yPixelOffset = M10 < -0.0f ? M10 :
                               (M10 == 0.0f && M11 < -0.0f ? M11 : 0.0f);
            for (imgy = srcY0; imgy < srcY1; imgy++) {
                s32 imgRowByteStart = imgy * imgRowBytes;
                for (imgx = srcX0; imgx < srcX1; imgx++) {
                    s32 dx = round(imgx * M00 + imgy * M01 + M02 + xPixelOffset);
                    s32 dy = round(imgx * M10 + imgy * M11 + M12 + yPixelOffset);
                    if (dx >= clip.x && dx < clip.x + clip.w && dy >= clip.y && dy < clip.y + clip.h) {
                        s32 imgColByteStart = imgRowByteStart + imgx * CELL_BYTES;
                        u8 srcA = gutil_apply_global_alpha(img[imgColByteStart + 3], alpha);
                        if (srcA == 0) {
                            continue;
                        }
                        u8 b = isBitmapFontDraw ? fontRGB.c2 : img[imgColByteStart + 0];
                        u8 g = isBitmapFontDraw ? fontRGB.c1 : img[imgColByteStart + 1];
                        u8 r = isBitmapFontDraw ? fontRGB.c0 : img[imgColByteStart + 2];
                        s32 cvsColByteStart = dy * cvsRowBytes + dx * CELL_BYTES;
                        gutil_blend_straight_bgra(canvas + cvsColByteStart, b, g, r, srcA);
                    }
                }
            }
            process = 1;
        }
    }
    if (process) {
        env->push_int(runtime->stack, 0);// success
    } else {
        env->push_int(runtime->stack, 1);// failer
    }
    return 0;
}


static java_native_method method_glfm_table[] = {
        {"org/mini/gl/GLMath", "f2b",                                  "([F[B)[B",                                 org_mini_glfm_utils_Gutil_f2b},
        {"org/mini/gl/GLMath", "vec_add",                              "([F[F[F)[F",                               org_mini_glfm_utils_Gutil_vec_add},
        {"org/mini/gl/GLMath", "vec_sub",                              "([F[F[F)[F",                               org_mini_glfm_utils_Gutil_vec_sub},
        {"org/mini/gl/GLMath", "vec_scale",                            "([F[FF)[F",                                org_mini_glfm_utils_Gutil_vec_scale},
        {"org/mini/gl/GLMath", "vec_mul_inner",                        "([F[F)[F",                                 org_mini_glfm_utils_Gutil_vec_mul_inner},
        {"org/mini/gl/GLMath", "vec_len",                              "([F)F",                                    org_mini_glfm_utils_Gutil_vec_len},
        {"org/mini/gl/GLMath", "vec_normal",                           "([F[F)[F",                                 org_mini_glfm_utils_Gutil_vec_normal},
        {"org/mini/gl/GLMath", "vec_mul_cross",                        "([F[F[F)[F",                               org_mini_glfm_utils_Gutil_vec_mul_cross},
        {"org/mini/gl/GLMath", "vec_reflect",                          "([F[F[F)[F",                               org_mini_glfm_utils_Gutil_vec_reflect},
        {"org/mini/gl/GLMath", "vec4_slerp",                           "([F[F[FF)[F",                              org_mini_glfw_utils_Gutil_vec4_slerp},
        {"org/mini/gl/GLMath", "vec4_from_mat4x4",                     "([F[F[FF)[F",                              org_mini_glfw_utils_Gutil_vec4_from_mat4x4},
        {"org/mini/gl/GLMath", "mat4x4_identity",                      "([F)[F",                                   org_mini_glfm_utils_Gutil_mat4x4_identity},
        {"org/mini/gl/GLMath", "mat4x4_dup",                           "([F[F)[F",                                 org_mini_glfm_utils_Gutil_mat4x4_dup},
        {"org/mini/gl/GLMath", "mat4x4_row",                           "([F[FI)[F",                                org_mini_glfm_utils_Gutil_mat4x4_row},
        {"org/mini/gl/GLMath", "mat4x4_col",                           "([F[FI)[F",                                org_mini_glfm_utils_Gutil_mat4x4_col},
        {"org/mini/gl/GLMath", "mat4x4_transpose",                     "([F[F)[F",                                 org_mini_glfm_utils_Gutil_mat4x4_transpose},
        {"org/mini/gl/GLMath", "mat4x4_add",                           "([F[F[F)[F",                               org_mini_glfm_utils_Gutil_mat4x4_add},
        {"org/mini/gl/GLMath", "mat4x4_sub",                           "([F[F[F)[F",                               org_mini_glfm_utils_Gutil_mat4x4_sub},
        {"org/mini/gl/GLMath", "mat4x4_mul",                           "([F[F[F)[F",                               org_mini_glfm_utils_Gutil_mat4x4_mul},
        {"org/mini/gl/GLMath", "mat4x4_mul_vec4",                      "([F[F[F)[F",                               org_mini_glfm_utils_Gutil_mat4x4_mul_vec4},
        {"org/mini/gl/GLMath", "mat4x4_from_vec3_mul_outer",           "([F[F[F)[F",                               org_mini_glfm_utils_Gutil_mat4x4_from_vec3_mul_outer},
        {"org/mini/gl/GLMath", "mat4x4_translate",                     "([FFFF)[F",                                org_mini_glfm_utils_Gutil_mat4x4_translate},
        {"org/mini/gl/GLMath", "mat4x4_translate_in_place",            "([FFFF)[F",                                org_mini_glfm_utils_Gutil_mat4x4_translate_in_place},
        {"org/mini/gl/GLMath", "mat4x4_scale",                         "([F[FF)[F",                                org_mini_glfm_utils_Gutil_mat4x4_scale},
        {"org/mini/gl/GLMath", "mat4x4_scale_aniso",                   "([F[FFFF)[F",                              org_mini_glfm_utils_Gutil_mat4x4_scale_aniso},
        {"org/mini/gl/GLMath", "mat4x4_rotate",                        "([F[FFFFF)[F",                             org_mini_glfm_utils_Gutil_mat4x4_rotate},
        {"org/mini/gl/GLMath", "mat4x4_rotateX",                       "([F[FF)[F",                                org_mini_glfm_utils_Gutil_mat4x4_rotateX},
        {"org/mini/gl/GLMath", "mat4x4_rotateY",                       "([F[FF)[F",                                org_mini_glfm_utils_Gutil_mat4x4_rotateY},
        {"org/mini/gl/GLMath", "mat4x4_rotateZ",                       "([F[FF)[F",                                org_mini_glfm_utils_Gutil_mat4x4_rotateZ},
        {"org/mini/gl/GLMath", "mat4x4_invert",                        "([F[F)[F",                                 org_mini_glfm_utils_Gutil_mat4x4_invert},
        {"org/mini/gl/GLMath", "mat4x4_orthonormalize",                "([F[F)[F",                                 org_mini_glfm_utils_Gutil_mat4x4_orthonormalize},
        {"org/mini/gl/GLMath", "mat4x4_ortho",                         "([FFFFFFF)[F",                             org_mini_glfm_utils_Gutil_mat4x4_ortho},
        {"org/mini/gl/GLMath", "mat4x4_frustum",                       "([FFFFFFF)[F",                             org_mini_glfm_utils_Gutil_mat4x4_frustum},
        {"org/mini/gl/GLMath", "mat4x4_perspective",                   "([FFFFF)[F",                               org_mini_glfm_utils_Gutil_mat4x4_perspective},
        {"org/mini/gl/GLMath", "mat4x4_look_at",                       "([F[F[F[F)[F",                             org_mini_glfm_utils_Gutil_mat4x4_look_at},
        {"org/mini/gl/GLMath", "mat4x4_trans_rotate_scale",            "([F[F[F[F)[F",                             org_mini_glfm_utils_Gutil_mat4x4_trans_rotate_scale},
        {"org/mini/gl/GLMath", "img_fill",                             "([BIII)V",                                 org_mini_glfm_utils_Gutil_img_fill},
        {"org/mini/gl/GLMath", "img_draw",                             "([BI[BIIIIIFFFFFFFZI)I",                   org_mini_glfm_utils_Gutil_img_draw},
        {"org/mini/glfm/Glfm", "glfmSetCallBack",                      "(JLorg/mini/glfm/GlfmCallBack;)V",         org_mini_glfm_Glfm_glfmSetCallBack},
        {"org/mini/glfm/Glfm", "glfmRequestDestroyApp",                "()V",                                     org_mini_glfm_Glfm_glfmRequestDestroyApp},
        {"org/mini/glfm/Glfm", "glfmSetDisplayConfig",                 "(JIIIII)V",                                org_mini_glfm_Glfm_glfmSetDisplayConfig},
        {"org/mini/glfm/Glfm", "glfmSwapBuffers",                      "(J)V",                                     org_mini_glfm_Glfm_glfmSwapBuffers},
        {"org/mini/glfm/Glfm", "glfmIsHapticFeedbackSupported",        "(J)Z",                                     org_mini_glfm_Glfm_glfmIsHapticFeedbackSupported},
        {"org/mini/glfm/Glfm", "glfmPerformHapticFeedback",            "(JI)V",                                    org_mini_glfm_Glfm_glfmPerformHapticFeedback},
        {"org/mini/glfm/Glfm", "glfmIsMetalSupported",                 "(J)Z",                                     org_mini_glfm_Glfm_glfmIsMetalSupported},
        {"org/mini/glfm/Glfm", "glfmGetMetalView",                     "(J)J",                                     org_mini_glfm_Glfm_glfmGetMetalView},
        {"org/mini/glfm/Glfm", "glfmSetSupportedInterfaceOrientation", "(JI)V",                                    org_mini_glfm_Glfm_glfmSetSupportedInterfaceOrientation},
        {"org/mini/glfm/Glfm", "glfmGetInterfaceOrientation",          "(J)I",                                     org_mini_glfm_Glfm_glfmGetInterfaceOrientation},
        {"org/mini/glfm/Glfm", "glfmGetSupportedInterfaceOrientation", "(J)I",                                     org_mini_glfm_Glfm_glfmGetSupportedInterfaceOrientation},
        {"org/mini/glfm/Glfm", "glfmSetMultitouchEnabled",             "(JZ)V",                                    org_mini_glfm_Glfm_glfmSetMultitouchEnabled},
        {"org/mini/glfm/Glfm", "glfmGetMultitouchEnabled",             "(J)Z",                                     org_mini_glfm_Glfm_glfmGetMultitouchEnabled},
        {"org/mini/glfm/Glfm", "glfmGetDisplayWidth",                  "(J)I",                                     org_mini_glfm_Glfm_glfmGetDisplayWidth},
        {"org/mini/glfm/Glfm", "glfmGetDisplayHeight",                 "(J)I",                                     org_mini_glfm_Glfm_glfmGetDisplayHeight},
        {"org/mini/glfm/Glfm", "glfmGetDisplayScale",                  "(J)D",                                     org_mini_glfm_Glfm_glfmGetDisplayScale},
        {"org/mini/glfm/Glfm", "glfmGetDisplayChromeInsets",           "(J[D)V",                                   org_mini_glfm_Glfm_glfmGetDisplayChromeInsets},
        {"org/mini/glfm/Glfm", "glfmGetDisplayChrome",                 "(J)I",                                     org_mini_glfm_Glfm_glfmGetDisplayChrome},
        {"org/mini/glfm/Glfm", "glfmSetDisplayChrome",                 "(JI)V",                                    org_mini_glfm_Glfm_glfmSetDisplayChrome},
        {"org/mini/glfm/Glfm", "glfmGetRenderingAPI",                  "(J)I",                                     org_mini_glfm_Glfm_glfmGetRenderingAPI},
        {"org/mini/glfm/Glfm", "glfmHasTouch",                         "(J)Z",                                     org_mini_glfm_Glfm_glfmHasTouch},
        {"org/mini/glfm/Glfm", "glfmSetMouseCursor",                   "(JI)V",                                    org_mini_glfm_Glfm_glfmSetMouseCursor},
        {"org/mini/glfm/Glfm", "glfmExtensionSupported",               "(Ljava/lang/String;)Z",                    org_mini_glfm_Glfm_glfmExtensionSupported},
        {"org/mini/glfm/Glfm", "glfmSetKeyboardVisible",               "(JZ)V",                                    org_mini_glfm_Glfm_glfmSetKeyboardVisible},
        {"org/mini/glfm/Glfm", "glfmIsKeyboardVisible",                "(J)Z",                                     org_mini_glfm_Glfm_glfmIsKeyboardVisible},
        {"org/mini/glfm/Glfm", "glfmGetResRoot",                       "()Ljava/lang/String;",                     org_mini_glfm_Glfm_glfmGetResRoot},
        {"org/mini/glfm/Glfm", "glfmGetSaveRoot",                      "()Ljava/lang/String;",                     org_mini_glfm_Glfm_glfmGetSaveRoot},
        {"org/mini/glfm/Glfm", "getBundleId",                           "()Ljava/lang/String;",                     org_mini_glfm_Glfm_getBundleId},
        {"org/mini/glfm/Glfm", "glfmGetClipBoardContent",              "()Ljava/lang/String;",                     org_mini_glfm_Glfm_glfmGetClipBoardContent},
        {"org/mini/glfm/Glfm", "glfmSetClipBoardContent",              "(Ljava/lang/String;)V",                    org_mini_glfm_Glfm_glfmSetClipBoardContent},
        {"org/mini/glfm/Glfm", "glfmPickPhotoAlbum",                   "(JII)V",                                   org_mini_glfm_Glfm_glfmPickPhotoAlbum},
        {"org/mini/glfm/Glfm", "glfmPickPhotoCamera",                  "(JII)V",                                   org_mini_glfm_Glfm_glfmPickPhotoCamera},
        {"org/mini/glfm/Glfm", "glfmImageCrop",                        "(JILjava/lang/String;IIII)V",              org_mini_glfm_Glfm_glfmImageCrop},
        {"org/mini/glfm/Glfm", "glfmPlayVideo",                        "(JLjava/lang/String;Ljava/lang/String;)J", org_mini_glfm_Glfm_glfmPlayVideo},
        {"org/mini/glfm/Glfm", "glfmPauseVideo",                       "(JJ)V",                                    org_mini_glfm_Glfm_glfmPauseVideo},
        {"org/mini/glfm/Glfm", "glfmStopVideo",                        "(JJ)V",                                    org_mini_glfm_Glfm_glfmStopVideo},
        {"org/mini/glfm/Glfm", "glfmStartVideo",                       "(JJ)V",                                    org_mini_glfm_Glfm_glfmStartVideo},
        {"org/mini/glfm/Glfm", "glfmOpenOtherApp",                     "([B[BI)I",                                 org_mini_glfm_Glfm_glfmOpenOtherApp},
        {"org/mini/glfm/Glfm", "glfmRemoteMethodCall",                 "([B)Ljava/lang/String;",                   org_mini_glfm_Glfm_glfmRemoteMethodCall},
        {"org/mini/glfm/Glfm", "glfmBuyAppleProductById",              "(J[B[B)V",                                 org_mini_glfm_Glfm_glfmBuyAppleProductById},
        {"org/mini/glfm/Glfm", "glfmBuyAppleProductByIdWithOrder",      "(J[B[B[B)V",                               org_mini_glfm_Glfm_glfmBuyAppleProductByIdWithOrder},
        {"org/mini/glfm/Glfm", "glfmSetScreenSaverEnabled",            "(JZ)V",                                    org_mini_glfm_Glfm_glfmSetScreenSaverEnabled},
        {"org/mini/glfm/Glfm", "glfmIsScreenSaverEnabled",             "(J)Z",                                     org_mini_glfm_Glfm_glfmIsScreenSaverEnabled},
        {"org/mini/glfm/Glfm", "glfmSetScreenBrightness",              "(JF)V",                                    org_mini_glfm_Glfm_glfmSetScreenBrightness},
        {"org/mini/glfm/Glfm", "glfmGetScreenBrightness",              "(J)F",                                     org_mini_glfm_Glfm_glfmGetScreenBrightness},

};

s32 count_GlfmFuncTable() {
    return sizeof(method_glfm_table) / sizeof(java_native_method);
}

__refer ptr_GlfmFuncTable() {
    return &method_glfm_table[0];
}
