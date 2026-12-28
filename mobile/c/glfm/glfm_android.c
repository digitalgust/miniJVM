/*
 GLFM
 https://github.com/brackeen/glfm
 Copyright (c) 2014-2021 David Brackeen
 
 This software is provided 'as-is', without any express or implied warranty.
 In no event will the authors be held liable for any damages arising from the
 use of this software. Permission is granted to anyone to use this software
 for any purpose, including commercial applications, and to alter it and
 redistribute it freely, subject to the following restrictions:
 
 1. The origin of this software must not be misrepresented; you must not
    claim that you wrote the original software. If you use this software in a
    product, an acknowledgment in the product documentation would be appreciated
    but is not required.
 2. Altered source versions must be plainly marked as such, and must not be
    misrepresented as being the original software.
 3. This notice may not be removed or altered from any source distribution.
 */

#include "glfm.h"

#ifdef GLFM_PLATFORM_ANDROID

#include "android_native_app_glue.h"
#include "glfm_internal.h"
#include <EGL/egl.h>
#include <android/log.h>
#include <android/choreographer.h>
#include <math.h>
#include <android/sensor.h>
#include <android/window.h>
#include <dlfcn.h>
#include <unistd.h>
#include <sys/stat.h>
#include "utf8_string.h"

#ifdef NDEBUG
#define LOG_DEBUG(...) do { } while (0)
#else
#define LOG_DEBUG(...) __android_log_print(ANDROID_LOG_INFO, "GLFM", __VA_ARGS__)
#endif

#ifndef ASENSOR_TYPE_ROTATION_VECTOR
#define ASENSOR_TYPE_ROTATION_VECTOR      11
#endif


//#define LOG_LIFECYCLE(...) __android_log_print(ANDROID_LOG_INFO, "GLFM", __VA_ARGS__)
#define LOG_LIFECYCLE(...) do { } while (0)

// MARK: Platform data (global singleton)

#define MAX_SIMULTANEOUS_TOUCHES 5
#define LOOPER_ID_SENSOR_EVENT_QUEUE 0xdb2a20
// Same as iOS
#define SENSOR_UPDATE_INTERVAL_MICROS ((int)(0.01 * 1000000))
#define RESIZE_EVENT_MAX_WAIT_FRAMES 5

static void glfm__setAllRequestedSensorsEnabled(GLFMDisplay *display, bool enable);

static void glfm__reportOrientationChangeIfNeeded(GLFMDisplay *display);

static void glfm__updateSurfaceSizeIfNeeded(GLFMDisplay *display, bool force);

typedef struct {
    struct android_app *app;

    bool multitouchEnabled;

    ARect keyboardFrame;
    bool keyboardVisible;
    int keyboardHeight;

    bool animating;
    bool hasInited;
    bool refreshRequested;
    AChoreographer *choreographer;
    void (*postFrame)(AChoreographer *, void (*)(int64_t, void *), void *);
    bool framePending;
    bool frameReady;
    double framePeriod;
    double nextFrame;

    EGLDisplay eglDisplay;
    EGLSurface eglSurface;
    EGLConfig eglConfig;
    EGLContext eglContext;
    bool eglContextCurrent;

    int32_t width;
    int32_t height;
    double scale;
    int resizeEventWaitFrames;

    GLFMDisplay *display;
    GLFMRenderingAPI renderingAPI;

    ASensorEventQueue *sensorEventQueue;
    GLFMSensorEvent sensorEvent[GLFM_NUM_SENSORS];
    bool sensorEventValid[GLFM_NUM_SENSORS];
    bool deviceSensorEnabled[GLFM_NUM_SENSORS];

    GLFMInterfaceOrientation orientation;

    JNIEnv *jniEnv;
    char *clipBoardStr;

    // Screen control
    bool screenSaverEnabled;
    float screenBrightness;

} GLFMPlatformData;

static GLFMPlatformData *platformDataGlobal = NULL;

// MARK: JNI code

#define glfm__wasJavaExceptionThrown() \
    ((*jni)->ExceptionCheck(jni) ? ((*jni)->ExceptionClear(jni), true) : false)

#define glfm__clearJavaException() \
    if ((*jni)->ExceptionCheck(jni)) { \
        (*jni)->ExceptionClear(jni); \
    }

static jmethodID glfm__getJavaMethodID(JNIEnv *jni, jobject object, const char *name, const char *sig) {
    if (object) {
        jclass class = (*jni)->GetObjectClass(jni, object);
        jmethodID methodID = (*jni)->GetMethodID(jni, class, name, sig);
        (*jni)->DeleteLocalRef(jni, class);
        return glfm__wasJavaExceptionThrown() ? NULL : methodID;
    } else {
        return NULL;
    }
}

static jfieldID glfm__getJavaFieldID(JNIEnv *jni, jobject object, const char *name, const char *sig) {
    if (object) {
        jclass class = (*jni)->GetObjectClass(jni, object);
        jfieldID fieldID = (*jni)->GetFieldID(jni, class, name, sig);
        (*jni)->DeleteLocalRef(jni, class);
        return glfm__wasJavaExceptionThrown() ? NULL : fieldID;
    } else {
        return NULL;
    }
}

static jfieldID glfm__getJavaStaticFieldID(JNIEnv *jni, jclass class, const char *name, const char *sig) {
    if (class) {
        jfieldID fieldID = (*jni)->GetStaticFieldID(jni, class, name, sig);
        return glfm__wasJavaExceptionThrown() ? NULL : fieldID;
    } else {
        return NULL;
    }
}

static jmethodID glfm__getJavaStaticMethodID(JNIEnv *jni, jclass clazz, const char *name,
                                             const char *sig) {
    if (clazz) {
        jmethodID methodID = (*jni)->GetStaticMethodID(jni, clazz, name, sig);
        return glfm__wasJavaExceptionThrown() ? NULL : methodID;
    } else {
        return NULL;
    }
}

#define glfm__callStaticJavaMethod(jni, clazz, methodName, methodSig, returnType) \
    (*jni)->CallStatic##returnType##Method(jni, clazz, \
        glfm__getJavaStaticMethodID(jni, clazz, methodName, methodSig))

#define glfm__callStaticJavaMethodWithArgs(jni, clazz, methodName, methodSig, returnType, ...) \
    (*jni)->CallStatic##returnType##Method(jni, clazz, \
        glfm__getJavaStaticMethodID(jni, clazz, methodName, methodSig), __VA_ARGS__)


#define glfm__callJavaMethod(jni, object, methodName, methodSig, returnType) \
    (*jni)->Call##returnType##Method(jni, object, \
        glfm__getJavaMethodID(jni, object, methodName, methodSig))

#define glfm__callJavaMethodWithArgs(jni, object, methodName, methodSig, returnType, ...) \
    (*jni)->Call##returnType##Method(jni, object, \
        glfm__getJavaMethodID(jni, object, methodName, methodSig), __VA_ARGS__)

#define glfm__getJavaField(jni, object, fieldName, fieldSig, fieldType) \
    (*jni)->Get##fieldType##Field(jni, object, \
        glfm__getJavaFieldID(jni, object, fieldName, fieldSig))

#define glfm__getJavaStaticField(jni, class, fieldName, fieldSig, fieldType) \
    (*jni)->GetStatic##fieldType##Field(jni, class, \
        glfm__getJavaStaticFieldID(jni, class, fieldName, fieldSig))

static void glfm__setOrientation(struct android_app *app) {
    static const int ActivityInfo_SCREEN_ORIENTATION_SENSOR = 0x00000004;
    static const int ActivityInfo_SCREEN_ORIENTATION_SENSOR_LANDSCAPE = 0x00000006;
    static const int ActivityInfo_SCREEN_ORIENTATION_SENSOR_PORTRAIT = 0x00000007;

    GLFMPlatformData *platformData = (GLFMPlatformData *) app->userData;
    GLFMInterfaceOrientation orientations = platformData->display->supportedOrientations;
    bool portraitRequested = (
            ((uint8_t) orientations & (uint8_t) GLFMInterfaceOrientationPortrait) ||
            ((uint8_t) orientations & (uint8_t) GLFMInterfaceOrientationPortraitUpsideDown));
    bool landscapeRequested = ((uint8_t) orientations & (uint8_t) GLFMInterfaceOrientationLandscape);
    int orientation;
    if (portraitRequested && landscapeRequested) {
        orientation = ActivityInfo_SCREEN_ORIENTATION_SENSOR;
    } else if (landscapeRequested) {
        orientation = ActivityInfo_SCREEN_ORIENTATION_SENSOR_LANDSCAPE;
    } else {
        orientation = ActivityInfo_SCREEN_ORIENTATION_SENSOR_PORTRAIT;
    }

    JNIEnv *jni = platformData->jniEnv;
    if ((*jni)->ExceptionCheck(jni)) {
        return;
    }

    glfm__callJavaMethodWithArgs(jni, app->activity->clazz, "setRequestedOrientation", "(I)V", Void, orientation);
    glfm__clearJavaException()
}

static jobject glfm__getDecorView(struct android_app *app) {
    GLFMPlatformData *platformData = (GLFMPlatformData *) app->userData;
    JNIEnv *jni = platformData->jniEnv;
    if ((*jni)->ExceptionCheck(jni)) {
        return NULL;
    }
    jobject window = glfm__callJavaMethod(jni, app->activity->clazz, "getWindow", "()Landroid/view/Window;", Object);
    if (!window || glfm__wasJavaExceptionThrown()) {
        return NULL;
    }
    jobject decorView = glfm__callJavaMethod(jni, window, "getDecorView", "()Landroid/view/View;", Object);
    (*jni)->DeleteLocalRef(jni, window);
    return glfm__wasJavaExceptionThrown() ? NULL : decorView;
}

static void glfm__setFullScreen(struct android_app *app, GLFMUserInterfaceChrome uiChrome) {
    static const unsigned int View_STATUS_BAR_HIDDEN = 0x00000001;
    static const unsigned int View_SYSTEM_UI_FLAG_LOW_PROFILE = 0x00000001;
    static const unsigned int View_SYSTEM_UI_FLAG_HIDE_NAVIGATION = 0x00000002;
    static const unsigned int View_SYSTEM_UI_FLAG_FULLSCREEN = 0x00000004;
    static const unsigned int View_SYSTEM_UI_FLAG_LAYOUT_STABLE = 0x00000100;
    static const unsigned int View_SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION = 0x00000200;
    static const unsigned int View_SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN = 0x00000400;
    static const unsigned int View_SYSTEM_UI_FLAG_IMMERSIVE_STICKY = 0x00001000;

    const int SDK_INT = app->activity->sdkVersion;
    if (SDK_INT < 11) {
        return;
    }

    GLFMPlatformData *platformData = (GLFMPlatformData *) app->userData;
    JNIEnv *jni = platformData->jniEnv;
    if ((*jni)->ExceptionCheck(jni)) {
        return;
    }

    jobject decorView = glfm__getDecorView(app);
    if (!decorView) {
        return;
    }
    if (uiChrome == GLFMUserInterfaceChromeNavigationAndStatusBar) {
        glfm__callJavaMethodWithArgs(jni, decorView, "setSystemUiVisibility", "(I)V", Void, 0);
    } else if (SDK_INT >= 11 && SDK_INT < 14) {
        glfm__callJavaMethodWithArgs(jni, decorView, "setSystemUiVisibility", "(I)V", Void, View_STATUS_BAR_HIDDEN);
    } else if (SDK_INT >= 14 && SDK_INT < 19) {
        if (uiChrome == GLFMUserInterfaceChromeNavigation) {
            glfm__callJavaMethodWithArgs(jni, decorView, "setSystemUiVisibility", "(I)V", Void,
                                         (jint) View_SYSTEM_UI_FLAG_FULLSCREEN);
        } else {
            glfm__callJavaMethodWithArgs(jni, decorView, "setSystemUiVisibility", "(I)V", Void,
                                         (jint) (View_SYSTEM_UI_FLAG_LOW_PROFILE | View_SYSTEM_UI_FLAG_FULLSCREEN));
        }
    } else if (SDK_INT >= 19) {
        if (uiChrome == GLFMUserInterfaceChromeNavigation) {
            glfm__callJavaMethodWithArgs(jni, decorView, "setSystemUiVisibility", "(I)V", Void,
                                         (jint) View_SYSTEM_UI_FLAG_FULLSCREEN);
        } else {
            glfm__callJavaMethodWithArgs(jni, decorView, "setSystemUiVisibility", "(I)V", Void,
                                         (jint) (View_SYSTEM_UI_FLAG_HIDE_NAVIGATION |
                                                 View_SYSTEM_UI_FLAG_FULLSCREEN |
                                                 View_SYSTEM_UI_FLAG_LAYOUT_STABLE |
                                                 View_SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION |
                                                 View_SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN |
                                                 View_SYSTEM_UI_FLAG_IMMERSIVE_STICKY));
        }
    }
    (*jni)->DeleteLocalRef(jni, decorView);
    glfm__clearJavaException()
}

/*
 * Move task to the back if it is root task. This make the back button have the same behavior
 * as the home button.
 *
 * Without this, when the user presses the back button, the loop in android_main() is exited, the
 * OpenGL context is destroyed, and the main thread is destroyed. The android_main() function
 * would be called again in the same process if the user returns to the app.
 *
 * When this, when the app is in the background, the app will pause in the ALooper_pollAll() call.
 */
static bool glfm__handleBackButton(struct android_app *app) {
    GLFMPlatformData *platformData = (GLFMPlatformData *) app->userData;
    JNIEnv *jni = platformData->jniEnv;
    if ((*jni)->ExceptionCheck(jni)) {
        return false;
    }

    jboolean handled = glfm__callJavaMethodWithArgs(jni, app->activity->clazz, "moveTaskToBack",
                                                    "(Z)Z", Boolean, false);
    return !glfm__wasJavaExceptionThrown() && handled;
}

// Internal function, shows the native keyboard
static bool glfm__setKeyboardVisible(GLFMPlatformData *platformData, bool visible) {
    static const int InputMethodManager_SHOW_FORCED = 2;

    JNIEnv *jni = platformData->jniEnv;
    if ((*jni)->ExceptionCheck(jni)) {
        return false;
    }

    jobject decorView = glfm__getDecorView(platformData->app);
    if (!decorView) {
        return false;
    }

    jclass contextClass = (*jni)->FindClass(jni, "android/content/Context");
    if (glfm__wasJavaExceptionThrown()) {
        (*jni)->DeleteLocalRef(jni, decorView);
        return false;
    }

    jstring imString = glfm__getJavaStaticField(jni, contextClass, "INPUT_METHOD_SERVICE",
                                                "Ljava/lang/String;", Object);
    if (!imString || glfm__wasJavaExceptionThrown()) {
        (*jni)->DeleteLocalRef(jni, contextClass);
        (*jni)->DeleteLocalRef(jni, decorView);
        return false;
    }
    jobject ime = glfm__callJavaMethodWithArgs(jni, platformData->app->activity->clazz,
                                               "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;",
                                               Object, imString);
    if (!ime || glfm__wasJavaExceptionThrown()) {
        (*jni)->DeleteLocalRef(jni, imString);
        (*jni)->DeleteLocalRef(jni, contextClass);
        (*jni)->DeleteLocalRef(jni, decorView);
        return false;
    }

    if (visible) {
        glfm__callJavaMethodWithArgs(jni, ime, "showSoftInput", "(Landroid/view/View;I)Z", Boolean,
                                     decorView, InputMethodManager_SHOW_FORCED);
    } else {
        jobject windowToken = glfm__callJavaMethod(jni, decorView, "getWindowToken", "()Landroid/os/IBinder;", Object);
        if (!windowToken || glfm__wasJavaExceptionThrown()) {
            (*jni)->DeleteLocalRef(jni, ime);
            (*jni)->DeleteLocalRef(jni, imString);
            (*jni)->DeleteLocalRef(jni, contextClass);
            (*jni)->DeleteLocalRef(jni, decorView);
            return false;
        }
        glfm__callJavaMethodWithArgs(jni, ime, "hideSoftInputFromWindow",
                                     "(Landroid/os/IBinder;I)Z", Boolean, windowToken, 0);
        (*jni)->DeleteLocalRef(jni, windowToken);
    }

    (*jni)->DeleteLocalRef(jni, ime);
    (*jni)->DeleteLocalRef(jni, imString);
    (*jni)->DeleteLocalRef(jni, contextClass);
    (*jni)->DeleteLocalRef(jni, decorView);

    return !glfm__wasJavaExceptionThrown();
}

// Internal function to show the text input dialog
static void glfm__showTextInput(GLFMDisplay *display, const char *initialText) {
    if (display) {
        GLFMPlatformData *platformData = (GLFMPlatformData *) display->platformData;
        JNIEnv *jni = platformData->jniEnv;

        jstring jInitialText = (*jni)->NewStringUTF(jni, initialText ? initialText : "");

        glfm__callJavaMethodWithArgs(jni, platformData->app->activity->clazz, "showTextInput",
                                     "(Ljava/lang/String;)V", Void, jInitialText);

        (*jni)->DeleteLocalRef(jni, jInitialText);
        glfm__clearJavaException();
    }
}

// Internal function to hide the text input dialog
static void glfm__hideTextInput(GLFMDisplay *display) {
    if (display) {
        GLFMPlatformData *platformData = (GLFMPlatformData *) display->platformData;
        JNIEnv *jni = platformData->jniEnv;

        glfm__callJavaMethod(jni, platformData->app->activity->clazz, "hideTextInput",
                             "()V", Void);
        glfm__clearJavaException();
    }
}

void glfmSetKeyboardVisible(GLFMDisplay *display, bool visible) {
    if (!display) {
        return;
    }
    GLFMPlatformData *platformData = (GLFMPlatformData *) display->platformData;
    JNIEnv *jni = platformData->jniEnv;

    if (visible) {
        glfm__callJavaMethod(jni, platformData->app->activity->clazz, "showSoftInput",
                             "()V", Void);
    } else {
        glfm__callJavaMethod(jni, platformData->app->activity->clazz, "hideSoftInput",
                             "()V", Void);
    }
    glfm__clearJavaException();
}

bool glfmIsKeyboardVisible(GLFMDisplay *display) {
    GLFMPlatformData *platformData = (GLFMPlatformData *) display->platformData;
    return platformData->keyboardVisible;
}

static void glfm__resetContentRect(GLFMPlatformData *platformData) {
    // Reset's NativeActivity's content rect so that onContentRectChanged acts as a
    // OnGlobalLayoutListener. This is needed to detect changes to getWindowVisibleDisplayFrame()
    // HACK: This uses undocumented fields.

    JNIEnv *jni = platformData->jniEnv;
    if ((*jni)->ExceptionCheck(jni)) {
        return;
    }

    jfieldID field = glfm__getJavaFieldID(jni, platformData->app->activity->clazz,
                                          "mLastContentWidth", "I");
    if (!field || glfm__wasJavaExceptionThrown()) {
        return;
    }

    (*jni)->SetIntField(jni, platformData->app->activity->clazz, field, -1);
    glfm__clearJavaException()
}

static ARect glfm__getWindowVisibleDisplayFrame(GLFMPlatformData *platformData, ARect defaultRect) {
    JNIEnv *jni = platformData->jniEnv;
    if ((*jni)->ExceptionCheck(jni)) {
        return defaultRect;
    }

    jobject decorView = glfm__getDecorView(platformData->app);
    if (!decorView) {
        return defaultRect;
    }

    jclass javaRectClass = (*jni)->FindClass(jni, "android/graphics/Rect");
    if (glfm__wasJavaExceptionThrown()) {
        return defaultRect;
    }

    jobject javaRect = (*jni)->AllocObject(jni, javaRectClass);
    if (glfm__wasJavaExceptionThrown()) {
        return defaultRect;
    }

    glfm__callJavaMethodWithArgs(jni, decorView, "getWindowVisibleDisplayFrame",
                                 "(Landroid/graphics/Rect;)V", Void, javaRect);
    if (glfm__wasJavaExceptionThrown()) {
        return defaultRect;
    }

    ARect rect;
    rect.left = glfm__getJavaField(jni, javaRect, "left", "I", Int);
    rect.right = glfm__getJavaField(jni, javaRect, "right", "I", Int);
    rect.top = glfm__getJavaField(jni, javaRect, "top", "I", Int);
    rect.bottom = glfm__getJavaField(jni, javaRect, "bottom", "I", Int);

    (*jni)->DeleteLocalRef(jni, javaRect);
    (*jni)->DeleteLocalRef(jni, javaRectClass);
    (*jni)->DeleteLocalRef(jni, decorView);

    if (glfm__wasJavaExceptionThrown()) {
        return defaultRect;
    } else {
        return rect;
    }
}

static uint32_t glfm__getUnicodeChar(GLFMPlatformData *platformData, AInputEvent *event) {
    JNIEnv *jni = platformData->jniEnv;
    if ((*jni)->ExceptionCheck(jni)) {
        return 0;
    }

    jint keyCode = AKeyEvent_getKeyCode(event);
    jint metaState = AKeyEvent_getMetaState(event);

    jclass keyEventClass = (*jni)->FindClass(jni, "android/view/KeyEvent");
    if (!keyEventClass || glfm__wasJavaExceptionThrown()) {
        return 0;
    }

    jmethodID getUnicodeChar = (*jni)->GetMethodID(jni, keyEventClass, "getUnicodeChar", "(I)I");
    jmethodID eventConstructor = (*jni)->GetMethodID(jni, keyEventClass, "<init>", "(II)V");

    jobject eventObject = (*jni)->NewObject(jni, keyEventClass, eventConstructor,
                                            (jint) AKEY_EVENT_ACTION_DOWN, keyCode);
    if (!eventObject || glfm__wasJavaExceptionThrown()) {
        return 0;
    }

    jint unicodeKey = (*jni)->CallIntMethod(jni, eventObject, getUnicodeChar, metaState);

    (*jni)->DeleteLocalRef(jni, eventObject);
    (*jni)->DeleteLocalRef(jni, keyEventClass);

    if (glfm__wasJavaExceptionThrown()) {
        return 0;
    } else {
        return (uint32_t) unicodeKey;
    }
}

// MARK: EGL

static bool glfm__eglContextInit(GLFMPlatformData *platformData) {

    // Available in eglext.h in API 18
    static const int EGL_CONTEXT_MAJOR_VERSION_KHR = 0x3098;
    static const int EGL_CONTEXT_MINOR_VERSION_KHR = 0x30FB;

    EGLint majorVersion = 0;
    EGLint minorVersion = 0;
    bool created = false;
    if (platformData->eglContext == EGL_NO_CONTEXT) {
        // OpenGL ES 3.2
        if (platformData->display->preferredAPI >= GLFMRenderingAPIOpenGLES32) {
            majorVersion = 3;
            minorVersion = 2;
            const EGLint contextAttribs[] = {EGL_CONTEXT_MAJOR_VERSION_KHR, majorVersion,
                                             EGL_CONTEXT_MINOR_VERSION_KHR, minorVersion, EGL_NONE};
            platformData->eglContext = eglCreateContext(platformData->eglDisplay,
                                                        platformData->eglConfig,
                                                        EGL_NO_CONTEXT, contextAttribs);
            created = platformData->eglContext != EGL_NO_CONTEXT;
        }
        // OpenGL ES 3.1
        if (!created && platformData->display->preferredAPI >= GLFMRenderingAPIOpenGLES31) {
            majorVersion = 3;
            minorVersion = 1;
            const EGLint contextAttribs[] = {EGL_CONTEXT_MAJOR_VERSION_KHR, majorVersion,
                                             EGL_CONTEXT_MINOR_VERSION_KHR, minorVersion, EGL_NONE};
            platformData->eglContext = eglCreateContext(platformData->eglDisplay,
                                                        platformData->eglConfig,
                                                        EGL_NO_CONTEXT, contextAttribs);
            created = platformData->eglContext != EGL_NO_CONTEXT;
        }
        // OpenGL ES 3.0
        if (!created && platformData->display->preferredAPI >= GLFMRenderingAPIOpenGLES3) {
            majorVersion = 3;
            minorVersion = 0;
            const EGLint contextAttribs[] = {EGL_CONTEXT_CLIENT_VERSION, majorVersion,
                                             EGL_NONE, EGL_NONE};
            platformData->eglContext = eglCreateContext(platformData->eglDisplay,
                                                        platformData->eglConfig,
                                                        EGL_NO_CONTEXT, contextAttribs);
            created = platformData->eglContext != EGL_NO_CONTEXT;
        }
        // OpenGL ES 2.0
        if (!created) {
            majorVersion = 2;
            minorVersion = 0;
            const EGLint contextAttribs[] = {EGL_CONTEXT_CLIENT_VERSION, majorVersion,
                                             EGL_NONE, EGL_NONE};
            platformData->eglContext = eglCreateContext(platformData->eglDisplay,
                                                        platformData->eglConfig,
                                                        EGL_NO_CONTEXT, contextAttribs);
            created = platformData->eglContext != EGL_NO_CONTEXT;
        }

        if (created) {
            eglQueryContext(platformData->eglDisplay, platformData->eglContext,
                            EGL_CONTEXT_MAJOR_VERSION_KHR, &majorVersion);
            if (majorVersion >= 3) {
                // This call fails on many (all?) devices.
                // When it fails, `minorVersion` is left unchanged.
                eglQueryContext(platformData->eglDisplay, platformData->eglContext,
                                EGL_CONTEXT_MINOR_VERSION_KHR, &minorVersion);
            }
            if (majorVersion == 3 && minorVersion == 2) {
                platformData->renderingAPI = GLFMRenderingAPIOpenGLES32;
            } else if (majorVersion == 3 && minorVersion == 1) {
                platformData->renderingAPI = GLFMRenderingAPIOpenGLES31;
            } else if (majorVersion == 3) {
                platformData->renderingAPI = GLFMRenderingAPIOpenGLES3;
            } else {
                platformData->renderingAPI = GLFMRenderingAPIOpenGLES2;
            }
        }
    }

    if (!eglMakeCurrent(platformData->eglDisplay, platformData->eglSurface,
                        platformData->eglSurface, platformData->eglContext)) {
        LOG_LIFECYCLE("eglMakeCurrent() failed");
        platformData->eglContextCurrent = false;
        return false;
    } else {
        platformData->eglContextCurrent = true;
        if (created && platformData->display) {
            LOG_LIFECYCLE("GL Context made current");
            if (platformData->display->surfaceCreatedFunc) {
                platformData->display->surfaceCreatedFunc(platformData->display,
                                                          platformData->width,
                                                          platformData->height);
            }
        }
        return true;
    }
}

static void glfm__eglContextDisable(GLFMPlatformData *platformData) {
    if (platformData->eglDisplay != EGL_NO_DISPLAY) {
        eglMakeCurrent(platformData->eglDisplay, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    }
    platformData->eglContextCurrent = false;
}

static void glfm__eglSurfaceInit(GLFMPlatformData *platformData) {
    if (platformData->eglSurface == EGL_NO_SURFACE) {
        platformData->eglSurface = eglCreateWindowSurface(platformData->eglDisplay,
                                                          platformData->eglConfig,
                                                          platformData->app->window, NULL);

        switch (platformData->display->swapBehavior) {
            case GLFMSwapBehaviorPlatformDefault:
                // Platform default, do nothing.
                break;
            case GLFMSwapBehaviorBufferPreserved:
                eglSurfaceAttrib(platformData->eglDisplay, platformData->eglSurface, EGL_SWAP_BEHAVIOR, EGL_BUFFER_PRESERVED);
                break;
            case GLFMSwapBehaviorBufferDestroyed:
                eglSurfaceAttrib(platformData->eglDisplay, platformData->eglSurface, EGL_SWAP_BEHAVIOR, EGL_BUFFER_DESTROYED);
        }
    }
}

static void glfm__eglLogConfig(GLFMPlatformData *platformData, EGLConfig config) {
    LOG_DEBUG("Config: %p", config);
    EGLint value;
    eglGetConfigAttrib(platformData->eglDisplay, config, EGL_RENDERABLE_TYPE, &value);
    LOG_DEBUG("  EGL_RENDERABLE_TYPE %i", value);
    eglGetConfigAttrib(platformData->eglDisplay, config, EGL_SURFACE_TYPE, &value);
    LOG_DEBUG("  EGL_SURFACE_TYPE    %i", value);
    eglGetConfigAttrib(platformData->eglDisplay, config, EGL_RED_SIZE, &value);
    LOG_DEBUG("  EGL_RED_SIZE        %i", value);
    eglGetConfigAttrib(platformData->eglDisplay, config, EGL_GREEN_SIZE, &value);
    LOG_DEBUG("  EGL_GREEN_SIZE      %i", value);
    eglGetConfigAttrib(platformData->eglDisplay, config, EGL_BLUE_SIZE, &value);
    LOG_DEBUG("  EGL_BLUE_SIZE       %i", value);
    eglGetConfigAttrib(platformData->eglDisplay, config, EGL_ALPHA_SIZE, &value);
    LOG_DEBUG("  EGL_ALPHA_SIZE      %i", value);
    eglGetConfigAttrib(platformData->eglDisplay, config, EGL_DEPTH_SIZE, &value);
    LOG_DEBUG("  EGL_DEPTH_SIZE      %i", value);
    eglGetConfigAttrib(platformData->eglDisplay, config, EGL_STENCIL_SIZE, &value);
    LOG_DEBUG("  EGL_STENCIL_SIZE    %i", value);
    eglGetConfigAttrib(platformData->eglDisplay, config, EGL_SAMPLE_BUFFERS, &value);
    LOG_DEBUG("  EGL_SAMPLE_BUFFERS  %i", value);
    eglGetConfigAttrib(platformData->eglDisplay, config, EGL_SAMPLES, &value);
    LOG_DEBUG("  EGL_SAMPLES         %i", value);
}

static bool glfm__eglInit(GLFMPlatformData *platformData) {
    if (platformData->eglDisplay != EGL_NO_DISPLAY) {
        glfm__eglSurfaceInit(platformData);
        return glfm__eglContextInit(platformData);
    }
    int rBits, gBits, bBits, aBits;
    int depthBits, stencilBits, samples;

    switch (platformData->display->colorFormat) {
        case GLFMColorFormatRGB565:
            rBits = 5;
            gBits = 6;
            bBits = 5;
            aBits = 0;
            break;
        case GLFMColorFormatRGBA8888:
        default:
            rBits = 8;
            gBits = 8;
            bBits = 8;
            aBits = 8;
            break;
    }

    switch (platformData->display->depthFormat) {
        case GLFMDepthFormatNone:
        default:
            depthBits = 0;
            break;
        case GLFMDepthFormat16:
            depthBits = 16;
            break;
        case GLFMDepthFormat24:
            depthBits = 24;
            break;
    }

    switch (platformData->display->stencilFormat) {
        case GLFMStencilFormatNone:
        default:
            stencilBits = 0;
            break;
        case GLFMStencilFormat8:
            stencilBits = 8;
            if (depthBits > 0) {
                // Many implementations only allow 24-bit depth with 8-bit stencil.
                depthBits = 24;
            }
            break;
    }

    samples = platformData->display->multisample == GLFMMultisample4X ? 4 : 0;

    EGLint majorVersion;
    EGLint minorVersion;
    EGLint format;
    EGLint numConfigs;

    platformData->eglDisplay = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    eglInitialize(platformData->eglDisplay, &majorVersion, &minorVersion);

    while (true) {
        const EGLint attribs[] = {
                EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
                EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
                EGL_RED_SIZE, rBits,
                EGL_GREEN_SIZE, gBits,
                EGL_BLUE_SIZE, bBits,
                EGL_ALPHA_SIZE, aBits,
                EGL_DEPTH_SIZE, depthBits,
                EGL_STENCIL_SIZE, stencilBits,
                EGL_SAMPLE_BUFFERS, samples > 0 ? 1 : 0,
                EGL_SAMPLES, samples > 0 ? samples : 0,
                EGL_NONE};

        eglChooseConfig(platformData->eglDisplay, attribs, &platformData->eglConfig, 1, &numConfigs);
        if (numConfigs) {
            // Found!
            //glfm__eglLogConfig(platformData, platformData->eglConfig);
            break;
        } else if (samples > 0) {
            // Try 2x multisampling or no multisampling
            samples -= 2;
        } else if (depthBits > 8) {
            // Try 16-bit depth or 8-bit depth
            depthBits -= 8;
        } else {
            // Failure
            static bool printedConfigs = false;
            if (!printedConfigs) {
                printedConfigs = true;
                LOG_DEBUG("eglChooseConfig() failed");
                EGLConfig configs[256];
                EGLint numTotalConfigs;
                if (eglGetConfigs(platformData->eglDisplay, configs, 256, &numTotalConfigs)) {
                    LOG_DEBUG("Num available configs: %i", numTotalConfigs);
                    int i;
                    for (i = 0; i < numTotalConfigs; i++) {
                        glfm__eglLogConfig(platformData, configs[i]);
                    }
                } else {
                    LOG_DEBUG("Couldn't get any EGL configs");
                }
            }

            glfm__reportSurfaceError(platformData->eglDisplay, "eglChooseConfig() failed");
            eglTerminate(platformData->eglDisplay);
            platformData->eglDisplay = EGL_NO_DISPLAY;
            return false;
        }
    }

    glfm__eglSurfaceInit(platformData);

    eglQuerySurface(platformData->eglDisplay, platformData->eglSurface, EGL_WIDTH,
                    &platformData->width);
    eglQuerySurface(platformData->eglDisplay, platformData->eglSurface, EGL_HEIGHT,
                    &platformData->height);
    eglGetConfigAttrib(platformData->eglDisplay, platformData->eglConfig, EGL_NATIVE_VISUAL_ID,
                       &format);

    ANativeWindow_setBuffersGeometry(platformData->app->window, 0, 0, format);

    return glfm__eglContextInit(platformData);
}

static void glfm__eglSurfaceDestroy(GLFMPlatformData *platformData) {
    if (platformData->eglSurface != EGL_NO_SURFACE) {
        eglDestroySurface(platformData->eglDisplay, platformData->eglSurface);
        platformData->eglSurface = EGL_NO_SURFACE;
    }
    glfm__eglContextDisable(platformData);
}

static void glfm__eglDestroy(GLFMPlatformData *platformData) {
    if (platformData->eglDisplay != EGL_NO_DISPLAY) {
        eglMakeCurrent(platformData->eglDisplay, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (platformData->eglContext != EGL_NO_CONTEXT) {
            eglDestroyContext(platformData->eglDisplay, platformData->eglContext);
            if (platformData->display) {
                LOG_LIFECYCLE("GL Context destroyed");
                if (platformData->display->surfaceDestroyedFunc) {
                    platformData->display->surfaceDestroyedFunc(platformData->display);
                }
            }
        }
        if (platformData->eglSurface != EGL_NO_SURFACE) {
            eglDestroySurface(platformData->eglDisplay, platformData->eglSurface);
        }
        eglTerminate(platformData->eglDisplay);
    }
    platformData->eglDisplay = EGL_NO_DISPLAY;
    platformData->eglContext = EGL_NO_CONTEXT;
    platformData->eglSurface = EGL_NO_SURFACE;
    platformData->eglContextCurrent = false;
}

static void glfm__eglCheckError(GLFMPlatformData *platformData) {
    EGLint err = eglGetError();
    if (err == EGL_BAD_SURFACE) {
        glfm__eglSurfaceDestroy(platformData);
        glfm__eglSurfaceInit(platformData);
    } else if (err == EGL_CONTEXT_LOST || err == EGL_BAD_CONTEXT) {
        if (platformData->eglContext != EGL_NO_CONTEXT) {
            platformData->eglContext = EGL_NO_CONTEXT;
            platformData->eglContextCurrent = false;
            if (platformData->display) {
                LOG_LIFECYCLE("GL Context lost");
                if (platformData->display->surfaceDestroyedFunc) {
                    platformData->display->surfaceDestroyedFunc(platformData->display);
                }
            }
        }
        glfm__eglContextInit(platformData);
    } else {
        glfm__eglDestroy(platformData);
        glfm__eglInit(platformData);
    }
}

static void glfm__drawFrame(GLFMPlatformData *platformData) {
    if (!platformData->eglContextCurrent) {
        // Probably a bad config (Happens on Android 2.3 emulator)
        return;
    }

    // Check for resize (or rotate)
    glfm__updateSurfaceSizeIfNeeded(platformData->display, false);

    // Tick and draw
    if (platformData->refreshRequested) {
        platformData->refreshRequested = false;
        if (platformData->display && platformData->display->surfaceRefreshFunc) {
            platformData->display->surfaceRefreshFunc(platformData->display);
        }
    }
    if (platformData->display && platformData->display->renderFunc) {
        platformData->display->renderFunc(platformData->display);
    }
}

// MARK: Native app glue extension

static bool ARectsEqual(ARect r1, ARect r2) {
    return r1.left == r2.left && r1.top == r2.top && r1.right == r2.right && r1.bottom == r2.bottom;
}

static void glfm__writeCmd(struct android_app *android_app, int8_t cmd) {
    write(android_app->msgwrite, &cmd, sizeof(cmd));
}

static void glfm__setContentRect(struct android_app *android_app, ARect rect) {
    pthread_mutex_lock(&android_app->mutex);
    android_app->pendingContentRect = rect;
    glfm__writeCmd(android_app, APP_CMD_CONTENT_RECT_CHANGED);
    while (!ARectsEqual(android_app->contentRect, android_app->pendingContentRect)) {
        pthread_cond_wait(&android_app->cond, &android_app->mutex);
    }
    pthread_mutex_unlock(&android_app->mutex);
}

static void glfm__onContentRectChanged(ANativeActivity *activity, const ARect *rect) {
    LOG_DEBUG("glfm__onContentRectChanged called: left=%d, top=%d, right=%d, bottom=%d",
              rect->left, rect->top, rect->right, rect->bottom);
    glfm__setContentRect((struct android_app *) activity->instance, *rect);
}

// MARK: Keyboard visibility

static ARect glfm__getDecorViewRect(GLFMPlatformData *platformData, ARect defaultRect) {
    JNIEnv *jni = platformData->jniEnv;
    if ((*jni)->ExceptionCheck(jni)) {
        return defaultRect;
    }

    jobject decorView = glfm__getDecorView(platformData->app);
    if (!decorView) {
        return defaultRect;
    }

    jintArray locationArray = (*jni)->NewIntArray(jni, 2);
    if (!locationArray) {
        (*jni)->DeleteLocalRef(jni, decorView);
        return defaultRect;
    }

    jint location[2] = {0};
    glfm__callJavaMethodWithArgs(jni, decorView, "getLocationInWindow", "([I)V", Void, locationArray);
    (*jni)->GetIntArrayRegion(jni, locationArray, 0, 2, location);
    (*jni)->DeleteLocalRef(jni, locationArray);
    if ((*jni)->ExceptionCheck(jni)) {
        (*jni)->DeleteLocalRef(jni, decorView);
        return defaultRect;
    }

    jint width = glfm__callJavaMethod(jni, decorView, "getWidth", "()I", Int);
    jint height = glfm__callJavaMethod(jni, decorView, "getHeight", "()I", Int);
    (*jni)->DeleteLocalRef(jni, decorView);
    if ((*jni)->ExceptionCheck(jni)) {
        return defaultRect;
    }

    ARect result;
    result.left = location[0];
    result.top = location[1];
    result.right = location[0] + width;
    result.bottom = location[1] + height;
    return result;
}

static void glfm__updateKeyboardVisibility(GLFMPlatformData *platformData) {
    // This function is now obsolete. All keyboard updates are handled by
    // Java_org_minijvm_activity_JvmNativeActivity_onKeyboardHeightChanged
    // via the OnApplyWindowInsetsListener.
}

// MARK: App command callback

static void glfm__setAnimating(GLFMPlatformData *platformData, bool animating) {
    if (platformData->animating != animating) {
        platformData->animating = animating;
        platformData->frameReady = false;
        platformData->nextFrame = 0;
        platformData->refreshRequested = true;
        if (!platformData->hasInited && animating) {
            platformData->hasInited = true;
        } else if (platformData->display && platformData->display->focusFunc) {
            platformData->display->focusFunc(platformData->display, animating);
        }
        glfm__setAllRequestedSensorsEnabled(platformData->display, animating);
    }
}

static void glfm__onAppCmd(struct android_app *app, int32_t cmd) {
    GLFMPlatformData *platformData = (GLFMPlatformData *) app->userData;
    switch (cmd) {
        case APP_CMD_SAVE_STATE: {
            LOG_LIFECYCLE("APP_CMD_SAVE_STATE");
            break;
        }
        case APP_CMD_INIT_WINDOW: {
            LOG_LIFECYCLE("APP_CMD_INIT_WINDOW");
            const bool success = glfm__eglInit(platformData);
            if (!success) {
                glfm__eglCheckError(platformData);
            } else {
                // 窗口初始化成功后，先清空缓冲区
                if (platformData->eglContextCurrent) {
                    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
                    eglSwapBuffers(platformData->eglDisplay, platformData->eglSurface);
                    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
                }
            }
            platformData->refreshRequested = true;
            glfm__drawFrame(platformData);
            break;
        }
        case APP_CMD_WINDOW_RESIZED: {
            LOG_LIFECYCLE("APP_CMD_WINDOW_RESIZED");
            break;
        }
        case APP_CMD_TERM_WINDOW: {
            LOG_LIFECYCLE("APP_CMD_TERM_WINDOW");
            glfm__eglSurfaceDestroy(platformData);
            glfm__setAnimating(platformData, false);
            break;
        }
        case APP_CMD_WINDOW_REDRAW_NEEDED: {
            LOG_LIFECYCLE("APP_CMD_WINDOW_REDRAW_NEEDED");
            if (platformData->animating) {
                platformData->refreshRequested = true;
            } else {
                if (platformData->eglDisplay != EGL_NO_DISPLAY && platformData->eglSurface != EGL_NO_SURFACE) {
                    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
                    eglSwapBuffers(platformData->eglDisplay, platformData->eglSurface);
                }
            }
            break;
        }
        case APP_CMD_GAINED_FOCUS: {
            LOG_LIFECYCLE("APP_CMD_GAINED_FOCUS");
            glfm__setAnimating(platformData, true);
            // 从后台恢复时，强制刷新以解决闪烁问题
            if (platformData->eglContextCurrent) {
                // 清空双缓冲区以避免旧内容闪烁
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
                if (platformData->eglDisplay != EGL_NO_DISPLAY && platformData->eglSurface != EGL_NO_SURFACE) {
                    eglSwapBuffers(platformData->eglDisplay, platformData->eglSurface);
                }
                // 再次清空前缓冲区
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
            }
            platformData->refreshRequested = true;
            break;
        }
        case APP_CMD_LOST_FOCUS: {
            LOG_LIFECYCLE("APP_CMD_LOST_FOCUS");
            if (platformData->animating) {
                platformData->refreshRequested = true;
                glfm__drawFrame(platformData);
                glfm__setAnimating(platformData, false);
            }
            break;
        }
        case APP_CMD_CONTENT_RECT_CHANGED: {
            LOG_LIFECYCLE("APP_CMD_CONTENT_RECT_CHANGED");
            platformData->refreshRequested = true;
            pthread_mutex_lock(&app->mutex);
            app->contentRect = app->pendingContentRect;
            glfm__resetContentRect(platformData);
            pthread_cond_broadcast(&app->cond);
            pthread_mutex_unlock(&app->mutex);
            glfm__updateSurfaceSizeIfNeeded(platformData->display, true);
            glfm__reportOrientationChangeIfNeeded(platformData->display);
            break;
        }
        case APP_CMD_LOW_MEMORY: {
            LOG_LIFECYCLE("APP_CMD_LOW_MEMORY");
            if (platformData->display && platformData->display->lowMemoryFunc) {
                platformData->display->lowMemoryFunc(platformData->display);
            }
            break;
        }
        case APP_CMD_START: {
            LOG_LIFECYCLE("APP_CMD_START");
            glfm__setFullScreen(app, platformData->display->uiChrome);
            break;
        }
        case APP_CMD_RESUME: {
            LOG_LIFECYCLE("APP_CMD_RESUME");
            break;
        }
        case APP_CMD_PAUSE: {
            LOG_LIFECYCLE("APP_CMD_PAUSE");
            break;
        }
        case APP_CMD_STOP: {
            LOG_LIFECYCLE("APP_CMD_STOP");
            break;
        }
        case APP_CMD_DESTROY: {
            LOG_LIFECYCLE("APP_CMD_DESTROY");
            glfm__eglDestroy(platformData);
            break;
        }
        default: {
            // Do nothing
            break;
        }
    }
}

// MARK: Key and touch input callback

static const char *glfm__unicodeToUTF8(uint32_t unicode) {
    static char utf8[5];
    if (unicode < 0x80) {
        utf8[0] = (char) (unicode & 0x7fu);
        utf8[1] = 0;
    } else if (unicode < 0x800) {
        utf8[0] = (char) (0xc0u | (unicode >> 6u));
        utf8[1] = (char) (0x80u | (unicode & 0x3fu));
        utf8[2] = 0;
    } else if (unicode < 0x10000) {
        utf8[0] = (char) (0xe0u | (unicode >> 12u));
        utf8[1] = (char) (0x80u | ((unicode >> 6u) & 0x3fu));
        utf8[2] = (char) (0x80u | (unicode & 0x3fu));
        utf8[3] = 0;
    } else if (unicode < 0x110000) {
        utf8[0] = (char) (0xf0u | (unicode >> 18u));
        utf8[1] = (char) (0x80u | ((unicode >> 12u) & 0x3fu));
        utf8[2] = (char) (0x80u | ((unicode >> 6u) & 0x3fu));
        utf8[3] = (char) (0x80u | (unicode & 0x3fu));
        utf8[4] = 0;
    } else {
        utf8[0] = 0;
    }
    return utf8;
}

static int32_t glfm__onInputEvent(struct android_app *app, AInputEvent *event) {
    GLFMPlatformData *platformData = (GLFMPlatformData *) app->userData;
    const int32_t eventType = AInputEvent_getType(event);
    if (eventType == AINPUT_EVENT_TYPE_KEY) {
        unsigned int handled = 0;
        if (platformData->display && platformData->display->keyFunc) {
            int32_t aKeyCode = AKeyEvent_getKeyCode(event);
            int32_t aAction = AKeyEvent_getAction(event);
            if (aKeyCode != 0) {
                GLFMKey key;
                switch (aKeyCode) {
                    case AKEYCODE_DEL:
                        key = GLFMKeyBackspace;
                        break;
                    case AKEYCODE_TAB:
                        key = GLFMKeyTab;
                        break;
                    case AKEYCODE_ENTER:
                    case AKEYCODE_DPAD_CENTER:
                        key = GLFMKeyEnter;
                        break;
                    case AKEYCODE_ESCAPE:
                        key = GLFMKeyEscape;
                        break;
                    case AKEYCODE_SPACE:
                        key = GLFMKeySpace;
                        break;
                    case AKEYCODE_PAGE_UP:
                        key = GLFMKeyPageUp;
                        break;
                    case AKEYCODE_PAGE_DOWN:
                        key = GLFMKeyPageDown;
                        break;
                    case AKEYCODE_MOVE_END:
                        key = GLFMKeyEnd;
                        break;
                    case AKEYCODE_MOVE_HOME:
                        key = GLFMKeyHome;
                        break;
                    case AKEYCODE_DPAD_LEFT:
                        key = GLFMKeyLeft;
                        break;
                    case AKEYCODE_DPAD_UP:
                        key = GLFMKeyUp;
                        break;
                    case AKEYCODE_DPAD_RIGHT:
                        key = GLFMKeyRight;
                        break;
                    case AKEYCODE_DPAD_DOWN:
                        key = GLFMKeyDown;
                        break;
                    case AKEYCODE_FORWARD_DEL:
                        key = GLFMKeyDelete;
                        break;
                    case AKEYCODE_BACK:
                        key = GLFMKeyNavBack;
                        break;
                    case AKEYCODE_MENU:
                        key = GLFMKeyNavMenu;
                        break;
                    default:
                        // TODO: Send all keycodes?
                        if (aKeyCode >= AKEYCODE_0 && aKeyCode <= AKEYCODE_9) {
                            key = (GLFMKey) (aKeyCode - AKEYCODE_0 + '0');
                        } else if (aKeyCode >= AKEYCODE_A && aKeyCode <= AKEYCODE_Z) {
                            key = (GLFMKey) (aKeyCode - AKEYCODE_A + 'A');
                        } else {
                            key = (GLFMKey) 0;
                        }
                        break;
                }

                if (key != 0) {
                    if (aAction == AKEY_EVENT_ACTION_UP) {
                        handled = platformData->display->keyFunc(platformData->display, key,
                                                                 GLFMKeyActionReleased, 0);
                        if (handled == 0 && aKeyCode == AKEYCODE_BACK) {
                            handled = glfm__handleBackButton(app) ? 1 : 0;
                        }
                    } else if (aAction == AKEY_EVENT_ACTION_DOWN) {
                        GLFMKeyAction keyAction;
                        if (AKeyEvent_getRepeatCount(event) > 0) {
                            keyAction = GLFMKeyActionRepeated;
                        } else {
                            keyAction = GLFMKeyActionPressed;
                        }
                        handled = platformData->display->keyFunc(platformData->display, key,
                                                                 keyAction, 0);
                    } else if (aAction == AKEY_EVENT_ACTION_MULTIPLE) {
                        int32_t i;
                        for (i = AKeyEvent_getRepeatCount(event); i > 0; i--) {
                            handled |= platformData->display->keyFunc(platformData->display, key,
                                                                      GLFMKeyActionPressed, 0);
                            handled |= platformData->display->keyFunc(platformData->display, key,
                                                                      GLFMKeyActionReleased, 0);
                        }
                    }
                }
            }
        }
        if (platformData->display && platformData->display->charFunc) {
            int32_t aAction = AKeyEvent_getAction(event);
            if (aAction == AKEY_EVENT_ACTION_DOWN || aAction == AKEY_EVENT_ACTION_MULTIPLE) {
                uint32_t unicode = glfm__getUnicodeChar(platformData, event);
                if (unicode >= ' ') {
                    const char *str = glfm__unicodeToUTF8(unicode);
                    if (aAction == AKEY_EVENT_ACTION_DOWN) {
                        platformData->display->charFunc(platformData->display, str, 0);
                    } else {
                        int32_t i;
                        for (i = AKeyEvent_getRepeatCount(event); i > 0; i--) {
                            platformData->display->charFunc(platformData->display, str, 0);
                        }
                    }
                }
            }
        }
        return (int32_t) handled;
    } else if (eventType == AINPUT_EVENT_TYPE_MOTION) {
        if (platformData->display && platformData->display->touchFunc) {
            const int maxTouches = platformData->multitouchEnabled ? MAX_SIMULTANEOUS_TOUCHES : 1;
            const int32_t action = AMotionEvent_getAction(event);
            const uint32_t maskedAction = (uint32_t) action & (uint32_t) AMOTION_EVENT_ACTION_MASK;

            GLFMTouchPhase phase;
            bool validAction = true;

            switch (maskedAction) {
                case AMOTION_EVENT_ACTION_DOWN:
                case AMOTION_EVENT_ACTION_POINTER_DOWN:
                    phase = GLFMTouchPhaseBegan;
                    break;
                case AMOTION_EVENT_ACTION_UP:
                case AMOTION_EVENT_ACTION_POINTER_UP:
                case AMOTION_EVENT_ACTION_OUTSIDE:
                    phase = GLFMTouchPhaseEnded;
                    break;
                case AMOTION_EVENT_ACTION_MOVE:
                    phase = GLFMTouchPhaseMoved;
                    break;
                case AMOTION_EVENT_ACTION_CANCEL:
                    phase = GLFMTouchPhaseCancelled;
                    break;
                default:
                    phase = GLFMTouchPhaseCancelled;
                    validAction = false;
                    break;
            }
            if (validAction) {
                if (phase == GLFMTouchPhaseMoved) {
                    const size_t count = AMotionEvent_getPointerCount(event);
                    size_t i;
                    for (i = 0; i < count; i++) {
                        const int touchNumber = AMotionEvent_getPointerId(event, i);
                        if (touchNumber >= 0 && touchNumber < maxTouches) {
                            double x = (double) AMotionEvent_getX(event, i);
                            double y = (double) AMotionEvent_getY(event, i);
                            platformData->display->touchFunc(platformData->display, touchNumber,
                                                             phase, x, y);
                            //LOG_DEBUG("Touch: (num=%i, phase=%i) %f,%f", touchNumber, phase, x, y);
                        }
                    }
                } else {
                    const size_t index = (size_t) (((uint32_t) action &
                                                    (uint32_t) AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >>
                                                                                                        (uint32_t) AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
                    const int touchNumber = AMotionEvent_getPointerId(event, index);
                    if (touchNumber >= 0 && touchNumber < maxTouches) {
                        double x = (double) AMotionEvent_getX(event, index);
                        double y = (double) AMotionEvent_getY(event, index);
                        platformData->display->touchFunc(platformData->display, touchNumber,
                                                         phase, x, y);
                        //LOG_DEBUG("Touch: (num=%i, phase=%i) %f,%f", touchNumber, phase, x, y);
                    }
                }
            }
        }
        return 1;
    }
    return 0;
}

/**
 *
 * @param env
 * @return
 */
jobject copyAssets(JNIEnv *env, jobject jassetMgr, char *cpath) {
    //java.lang.String[] files=mgr.list("");
    jstring path = (*env)->NewStringUTF(env, cpath);
    jobjectArray stringArray = glfm__callJavaMethodWithArgs(env, jassetMgr, "list", "(Ljava/lang/String;)[Ljava/lang/String;",
                                                            Object, path);
    int stringCount = (*env)->GetArrayLength(env, stringArray);

    AAssetManager *nmgr = glfmAndroidGetActivity()->assetManager;
    const char *exDirRoot = glfmAndroidGetActivity()->externalDataPath;
    for (int i = 0; i < stringCount; i++) {
        jstring string = (jstring) ((*env)->GetObjectArrayElement(env, stringArray, i));
        const char *rawString = (*env)->GetStringUTFChars(env, string, 0);
        char assetpath[512];
        memset(assetpath, 0, 512);
        strcat(assetpath, cpath);
        if (strlen(cpath) != 0)strcat(assetpath, "/");
        strcat(assetpath, rawString);

        char expath[512];
        memset(expath, 0, 512);
        strcat(expath, exDirRoot);
        strcat(expath, "/");
        strcat(expath, assetpath);


        int fsize = -1;
        if (access(expath, F_OK) == 0) {
            FILE *fp;
            fp = fopen(expath, "r"); //C.zip in current directory, I use it as a test
            if (fp) {
                fseek(fp, 0, SEEK_END);
                fsize = ftell(fp);
                fclose(fp);
            }
//            int fd;
//            struct stat buf;
//            fd = fileno(fp);
//            int ret = fstat(fd, &buf);
//            if (ret == 0) {
//                long modify_time = buf.st_mtime;
//            }
        }

        AAsset *asset = AAssetManager_open(nmgr, assetpath, AASSET_MODE_UNKNOWN);
        if (asset) {
            if (AAsset_getLength(asset) != fsize) {//TODO file size not equire , need md5 match
                LOG_DEBUG("assets file =%s\n", assetpath);

                char buf[BUFSIZ];
                int nb_read = 0;
                FILE *outf = fopen(expath, "w");
                while ((nb_read = AAsset_read(asset, buf, BUFSIZ)) > 0)
                    fwrite(buf, nb_read, 1, outf);
                fclose(outf);
            }
            AAsset_close(asset);
        } else {
            LOG_DEBUG("assets dir =%s\n", assetpath);
            AAssetDir *assetDir = AAssetManager_openDir(nmgr, assetpath);
            mkdir(expath, S_IRWXU | S_IRWXG);
            copyAssets(env, jassetMgr, assetpath);
            AAssetDir_close(assetDir);
        }
        // Don't forget to call `ReleaseStringUTFChars` when you're done.
        (*env)->ReleaseStringUTFChars(env, string, rawString);
        (*env)->DeleteLocalRef(env, string);

    }
    (*env)->DeleteLocalRef(env, path);
}

/**
 *
 * @param display
 * @return
 */
static int copyFile2ExternData(struct android_app *app) {
    const char *expath = glfmGetResRoot();
    LOG_DEBUG("expath=%s\n", expath);

    //String[] listFiles = context.getAssets().list(rootDirFullPath);
    JNIEnv *env = ((GLFMPlatformData *) app->userData)->jniEnv;
    jobject context = glfm__callJavaMethod(env, app->activity->clazz, "getApplicationContext",
                                           "()Landroid/content/Context;", Object);

    //android.content.res.AssetManager mgr=context.getAssets();
    jobject amgr = glfm__callJavaMethod(env, context, "getAssets",
                                        "()Landroid/content/res/AssetManager;", Object);
    copyAssets(env, amgr, "");
    (*env)->DeleteLocalRef(env, context);
    (*env)->DeleteLocalRef(env, amgr);
    return 0;
}

// MARK: Main entry point

// Keep the deadline on the display timeline, including fractional refresh ratios.
static bool glfm__frameDue(GLFMPlatformData *data, double now, double tolerance) {
    if (now + tolerance < data->nextFrame) return false;
    if (now - data->nextFrame >= data->framePeriod) data->nextFrame = now;
    data->nextFrame += data->framePeriod;
    return true;
}

static void glfm__onVsync(int64_t frameTimeNanos, void *context) {
    GLFMPlatformData *data = context;
    data->framePending = false;
    if (data->animating) {
        data->frameReady = glfm__frameDue(data, frameTimeNanos * 1e-9, 0.001);
    }
}

static void glfm__requestVsync(GLFMPlatformData *data) {
    if (data->choreographer && !data->framePending) {
        data->framePending = true;
        data->postFrame(data->choreographer, glfm__onVsync, data);
    }
}

// Wait in the input looper so touches and lifecycle events can interrupt the wait.
static int glfm__pollTimeout(GLFMPlatformData *data) {
    if (!data->animating) return -1;
    if (data->frameReady) return 0;
    if (data->choreographer) {
        glfm__requestVsync(data);
        return -1;
    }
    return (int)ceil(fmax(0, data->nextFrame - glfmGetTime()) * 1000);
}

bool glfmSetFrameRate(GLFMDisplay *display, float fps) {
    if (!display || !display->platformData || !isfinite(fps) || fps < 1) return false;
    GLFMPlatformData *data = display->platformData;
    if (data->nextFrame > 0) {
        data->nextFrame += 1.0 / fps - data->framePeriod;
    }
    data->framePeriod = 1.0 / fps;
    return true;
}

void android_main(struct android_app *app) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    // Don't strip glue code. Although this is deprecated, it's easier with complex CMake files.
    app_dummy();
#pragma clang diagnostic pop

    LOG_LIFECYCLE("android_main");

    // Init platform data
    GLFMPlatformData *platformData;
    if (platformDataGlobal == NULL) {
        platformDataGlobal = calloc(1, sizeof(GLFMPlatformData));
    }
    platformData = platformDataGlobal;

    app->userData = platformData;
    app->onAppCmd = glfm__onAppCmd;
    app->onInputEvent = glfm__onInputEvent;
    app->activity->callbacks->onContentRectChanged = glfm__onContentRectChanged;
    LOG_DEBUG("Registered onContentRectChanged callback: %p", glfm__onContentRectChanged);
    platformData->app = app;
    platformData->refreshRequested = true;
    // Resolve at runtime so API 21 devices can still load the library.
    AChoreographer *(*getChoreographer)(void) = dlsym(RTLD_DEFAULT, "AChoreographer_getInstance");
    platformData->postFrame = dlsym(RTLD_DEFAULT, "AChoreographer_postFrameCallback64");
    platformData->choreographer = getChoreographer && platformData->postFrame ? getChoreographer() : NULL;
    platformData->framePending = false;
    platformData->frameReady = false;
    platformData->nextFrame = 0;
    platformData->framePeriod = 1.0 / 60;
    // Initialize screen control variables
    platformData->screenSaverEnabled = true;  // Default: allow screen to turn off
    platformData->screenBrightness = -1.0f;   // Default: use system brightness

    // Init java env
    JavaVM *vm = app->activity->vm;
    (*vm)->AttachCurrentThread(vm, &platformData->jniEnv, NULL);

    // Get display scale
    const int ACONFIGURATION_DENSITY_ANY = 0xfffe; // Added in API 21
    const int32_t density = AConfiguration_getDensity(app->config);
    if (density == ACONFIGURATION_DENSITY_DEFAULT || density == ACONFIGURATION_DENSITY_NONE ||
        density == ACONFIGURATION_DENSITY_ANY || density <= 0) {
        platformData->scale = 1.0;
    } else {
        platformData->scale = density / 160.0;
    }

    if (platformData->display == NULL) {
        LOG_LIFECYCLE("glfmMain");
        // Allocate the display once per process.
        // This should call glfmInit()
        platformData->display = calloc(1, sizeof(GLFMDisplay));
        platformData->display->platformData = platformData;
        platformData->display->supportedOrientations = GLFMInterfaceOrientationAll;
        platformData->display->swapBehavior = GLFMSwapBehaviorPlatformDefault;
        platformData->display->swapBehavior = GLFMSwapBehaviorBufferPreserved;
        platformData->orientation = glfmGetInterfaceOrientation(platformData->display);
        platformData->resizeEventWaitFrames = RESIZE_EVENT_MAX_WAIT_FRAMES;
        copyFile2ExternData(app);//gust add
    }
    // A new Activity needs a callback even when the VM and display survived.
    glfmMain(platformData->display);

    // Setup window params
    int32_t windowFormat;
    switch (platformData->display->colorFormat) {
        case GLFMColorFormatRGB565:
            windowFormat = WINDOW_FORMAT_RGB_565;
            break;
        case GLFMColorFormatRGBA8888:
        default:
            windowFormat = WINDOW_FORMAT_RGBA_8888;
            break;
    }
    bool fullscreen = platformData->display->uiChrome == GLFMUserInterfaceChromeFullscreen;
    ANativeActivity_setWindowFormat(app->activity, windowFormat);
    ANativeActivity_setWindowFlags(app->activity,
                                   fullscreen ? AWINDOW_FLAG_FULLSCREEN : 0,
                                   AWINDOW_FLAG_FULLSCREEN);
    glfm__setFullScreen(app, platformData->display->uiChrome);

    static bool windowAttributesSet = false;
    if (!windowAttributesSet) {
        windowAttributesSet = true;

        const int SDK_INT = app->activity->sdkVersion;
        JNIEnv *jni = platformData->jniEnv;

        if (SDK_INT >= 28) {
            static const int LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES = 0x00000001;

            jobject window = glfm__callJavaMethod(jni, app->activity->clazz, "getWindow",
                                                  "()Landroid/view/Window;", Object);
            jobject attributes = glfm__callJavaMethod(jni, window, "getAttributes",
                                                      "()Landroid/view/WindowManager$LayoutParams;",
                                                      Object);
            jclass clazz = (*jni)->GetObjectClass(jni, attributes);
            jfieldID layoutInDisplayCutoutMode = (*jni)->GetFieldID(jni, clazz,
                                                                    "layoutInDisplayCutoutMode", "I");

            (*jni)->SetIntField(jni, attributes, layoutInDisplayCutoutMode,
                                LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES);
            (*jni)->DeleteLocalRef(jni, clazz);
            (*jni)->DeleteLocalRef(jni, attributes);
            (*jni)->DeleteLocalRef(jni, window);
        }
    }

    // Run the main loop
    while (1) {
        int eventIdentifier;
        int events;
        struct android_poll_source *source;

        while ((eventIdentifier = ALooper_pollOnce(glfm__pollTimeout(platformData), NULL, &events,
                                                   (void **) &source)) >= 0) {
            if (source) {
                source->process(app, source);
            }

            if (eventIdentifier == LOOPER_ID_SENSOR_EVENT_QUEUE) {
                ASensorEvent event;
                bool sensorEventReceived[GLFM_NUM_SENSORS] = {0};
                while (ASensorEventQueue_getEvents(platformData->sensorEventQueue, &event, 1) > 0) {
                    if (event.type == ASENSOR_TYPE_ACCELEROMETER) {
                        const double G = (double) ASENSOR_STANDARD_GRAVITY;
                        // Convert to iOS format
                        GLFMSensorEvent *sensorEvent = &platformData->sensorEvent[GLFMSensorAccelerometer];
                        sensorEvent->sensor = GLFMSensorAccelerometer;
                        sensorEvent->timestamp = (double) event.timestamp / 1000000000.0;
                        sensorEvent->vector.x = (double) event.acceleration.x / -G;
                        sensorEvent->vector.y = (double) event.acceleration.y / -G;
                        sensorEvent->vector.z = (double) event.acceleration.z / -G;
                        sensorEventReceived[GLFMSensorAccelerometer] = true;
                        platformData->sensorEventValid[GLFMSensorAccelerometer] = true;
                    } else if (event.type == ASENSOR_TYPE_MAGNETIC_FIELD) {
                        GLFMSensorEvent *sensorEvent = &platformData->sensorEvent[GLFMSensorMagnetometer];
                        sensorEvent->sensor = GLFMSensorMagnetometer;
                        sensorEvent->timestamp = (double) event.timestamp / 1000000000.0;
                        sensorEvent->vector.x = (double) event.magnetic.x;
                        sensorEvent->vector.y = (double) event.magnetic.y;
                        sensorEvent->vector.z = (double) event.magnetic.z;
                        sensorEventReceived[GLFMSensorMagnetometer] = true;
                        platformData->sensorEventValid[GLFMSensorMagnetometer] = true;
                    } else if (event.type == ASENSOR_TYPE_GYROSCOPE) {
                        GLFMSensorEvent *sensorEvent = &platformData->sensorEvent[GLFMSensorGyroscope];
                        sensorEvent->sensor = GLFMSensorGyroscope;
                        sensorEvent->timestamp = (double) event.timestamp / 1000000000.0;
                        sensorEvent->vector.x = (double) event.vector.x;
                        sensorEvent->vector.y = (double) event.vector.y;
                        sensorEvent->vector.z = (double) event.vector.z;
                        sensorEventReceived[GLFMSensorGyroscope] = true;
                        platformData->sensorEventValid[GLFMSensorGyroscope] = true;
                    } else if (event.type == ASENSOR_TYPE_ROTATION_VECTOR) {
                        GLFMSensorEvent *sensorEvent = &platformData->sensorEvent[GLFMSensorRotationMatrix];
                        sensorEvent->sensor = GLFMSensorRotationMatrix;
                        sensorEvent->timestamp = (double) event.timestamp / 1000000000.0;

                        // Convert unit quaternion to rotation matrix
                        double qx = (double) event.vector.x;
                        double qy = (double) event.vector.y;
                        double qz = (double) event.vector.z;
                        double qw;

                        const int SDK_INT = platformData->app->activity->sdkVersion;
                        if (SDK_INT >= 18 && event.data[3] != 0.0f) {
                            qw = (double) event.data[3];
                        } else {
                            qw = 1 - (qx * qx + qy * qy + qz * qz);
                            qw = (qw > 0) ? sqrt(qw) : 0;
                        }

                        double qxx2 = qx * qx * 2;
                        double qxy2 = qx * qy * 2;
                        double qxz2 = qx * qz * 2;
                        double qxw2 = qx * qw * 2;
                        double qyy2 = qy * qy * 2;
                        double qyz2 = qy * qz * 2;
                        double qyw2 = qy * qw * 2;
                        double qzz2 = qz * qz * 2;
                        double qzw2 = qz * qw * 2;

                        sensorEvent->matrix.m00 = 1 - qyy2 - qzz2;
                        sensorEvent->matrix.m10 = qxy2 - qzw2;
                        sensorEvent->matrix.m20 = qxz2 + qyw2;
                        sensorEvent->matrix.m01 = qxy2 + qzw2;
                        sensorEvent->matrix.m11 = 1 - qxx2 - qzz2;
                        sensorEvent->matrix.m21 = qyz2 - qxw2;
                        sensorEvent->matrix.m02 = qxz2 - qyw2;
                        sensorEvent->matrix.m12 = qyz2 + qxw2;
                        sensorEvent->matrix.m22 = 1 - qxx2 - qyy2;

                        sensorEventReceived[GLFMSensorRotationMatrix] = true;
                        platformData->sensorEventValid[GLFMSensorRotationMatrix] = true;
                    }
                }

                // Send callbacks
                for (int i = 0; i < GLFM_NUM_SENSORS; i++) {
                    GLFMSensorFunc sensorFunc = platformData->display->sensorFuncs[i];
                    if (sensorFunc && sensorEventReceived[i]) {
                        sensorFunc(platformData->display, platformData->sensorEvent[i]);
                    }
                }
            }

            if (app->destroyRequested != 0) {
                LOG_LIFECYCLE("Destroying thread");
                if (platformData->sensorEventQueue) {
                    glfm__setAllRequestedSensorsEnabled(platformData->display, false);
                    ASensorManager *sensorManager = ASensorManager_getInstance();
                    ASensorManager_destroyEventQueue(sensorManager, platformData->sensorEventQueue);
                    platformData->sensorEventQueue = NULL;
                }
                glfm__eglDestroy(platformData);
                glfm__setAnimating(platformData, false);
                glfmDetach(platformData->display);
                (*vm)->DetachCurrentThread(vm);
                platformData->app = NULL;
                // App is destroyed, but android_main() can be called again in the same process.
                return;
            }
        }

        if (platformData->animating && platformData->display) {
            if (platformData->choreographer ? platformData->frameReady
                                            : glfm__frameDue(platformData, glfmGetTime(), 0)) {
                platformData->frameReady = false;
                // Queue before drawing so a blocking EGL swap cannot miss registration.
                glfm__requestVsync(platformData);
                glfm__drawFrame(platformData);
            }
        }
    }
}

// MARK: GLFM implementation

double glfmGetTime() {
    static int clockID;
    static time_t initTime;
    static bool initialized = false;

    struct timespec time;

    if (!initialized) {
        if (clock_gettime(CLOCK_MONOTONIC_RAW, &time) == 0) {
            clockID = CLOCK_MONOTONIC_RAW;
        } else if (clock_gettime(CLOCK_MONOTONIC, &time) == 0) {
            clockID = CLOCK_MONOTONIC;
        } else {
            clock_gettime(CLOCK_REALTIME, &time);
            clockID = CLOCK_REALTIME;
        }
        initTime = time.tv_sec;
        initialized = true;
    } else {
        clock_gettime(clockID, &time);
    }
    // Subtract by initTime to ensure that conversion to double keeps nanosecond accuracy
    return (time.tv_sec - initTime) + (double) time.tv_nsec / 1e9;
}

void glfmSwapBuffers(GLFMDisplay *display) {
    if (display) {
        GLFMPlatformData *platformData = (GLFMPlatformData *) display->platformData;
        EGLBoolean result = eglSwapBuffers(platformData->eglDisplay, platformData->eglSurface);
        if (!result) {
            glfm__eglCheckError(platformData);
        }
    }
}

void glfmSetSupportedInterfaceOrientation(GLFMDisplay *display, GLFMInterfaceOrientation supportedOrientations) {
    if (display && display->supportedOrientations != supportedOrientations) {
        display->supportedOrientations = supportedOrientations;
        GLFMPlatformData *platformData = (GLFMPlatformData *) display->platformData;
        glfm__setOrientation(platformData->app);
    }
}

static void glfm__updateSurfaceSizeIfNeeded(GLFMDisplay *display, bool force) {
    GLFMPlatformData *platformData = (GLFMPlatformData *) display->platformData;
    int32_t width;
    int32_t height;
    eglQuerySurface(platformData->eglDisplay, platformData->eglSurface, EGL_WIDTH, &width);
    eglQuerySurface(platformData->eglDisplay, platformData->eglSurface, EGL_HEIGHT, &height);
    if (width != platformData->width || height != platformData->height) {
        if (force || platformData->resizeEventWaitFrames <= 0) {
            LOG_LIFECYCLE("Resize: %i x %i", width, height);
            platformData->resizeEventWaitFrames = RESIZE_EVENT_MAX_WAIT_FRAMES;
            platformData->refreshRequested = true;
            platformData->width = width;
            platformData->height = height;
            glfm__reportOrientationChangeIfNeeded(platformData->display);
            if (platformData->display && platformData->display->surfaceResizedFunc) {
                platformData->display->surfaceResizedFunc(platformData->display, width, height);
            }
        } else {
            // Prefer to wait until after content rect changed, if possible
            platformData->resizeEventWaitFrames--;
        }
    }
}

static void glfm__reportOrientationChangeIfNeeded(GLFMDisplay *display) {
    GLFMPlatformData *platformData = (GLFMPlatformData *) display->platformData;
    GLFMInterfaceOrientation orientation = glfmGetInterfaceOrientation(display);
    if (platformData->orientation != orientation) {
        platformData->orientation = orientation;
        platformData->refreshRequested = true;
        if (display->orientationChangedFunc) {
            display->orientationChangedFunc(display, orientation);
        }
    }
}

GLFMInterfaceOrientation glfmGetInterfaceOrientation(GLFMDisplay *display) {
    static const int Surface_ROTATION_0 = 0;
    static const int Surface_ROTATION_90 = 1;
    static const int Surface_ROTATION_180 = 2;
    static const int Surface_ROTATION_270 = 3;

    GLFMPlatformData *platformData = (GLFMPlatformData *) display->platformData;
    JNIEnv *jni = platformData->jniEnv;
    jobject activity = platformData->app->activity->clazz;
    glfm__clearJavaException()
    jobject window = glfm__callJavaMethod(jni, activity, "getWindow", "()Landroid/view/Window;", Object);
    if (!window || glfm__wasJavaExceptionThrown()) {
        return GLFMInterfaceOrientationUnknown;
    }
    jobject windowManager = glfm__callJavaMethod(jni, window, "getWindowManager", "()Landroid/view/WindowManager;", Object);
    (*jni)->DeleteLocalRef(jni, window);
    if (!windowManager || glfm__wasJavaExceptionThrown()) {
        return GLFMInterfaceOrientationUnknown;
    }
    jobject windowDisplay = glfm__callJavaMethod(jni, windowManager, "getDefaultDisplay", "()Landroid/view/Display;", Object);
    (*jni)->DeleteLocalRef(jni, windowManager);
    if (!windowDisplay || glfm__wasJavaExceptionThrown()) {
        return GLFMInterfaceOrientationUnknown;
    }
    int rotation = glfm__callJavaMethod(jni, windowDisplay, "getRotation", "()I", Int);
    (*jni)->DeleteLocalRef(jni, windowDisplay);
    if (glfm__wasJavaExceptionThrown()) {
        return GLFMInterfaceOrientationUnknown;
    }

    if (rotation == Surface_ROTATION_0) {
        return GLFMInterfaceOrientationPortrait;
    } else if (rotation == Surface_ROTATION_90) {
        return GLFMInterfaceOrientationLandscapeRight;
    } else if (rotation == Surface_ROTATION_180) {
        return GLFMInterfaceOrientationPortraitUpsideDown;
    } else if (rotation == Surface_ROTATION_270) {
        return GLFMInterfaceOrientationLandscapeLeft;
    } else {
        return GLFMInterfaceOrientationUnknown;
    }
}

void glfmGetDisplaySize(GLFMDisplay *display, int *width, int *height) {
    GLFMPlatformData *platformData = (GLFMPlatformData *) display->platformData;
    *width = platformData->width;
    *height = platformData->height;
}

double glfmGetDisplayScale(GLFMDisplay *display) {
    GLFMPlatformData *platformData = (GLFMPlatformData *) display->platformData;
    return platformData->scale;
}

static bool glfm__getSafeInsets(GLFMDisplay *display, double *top, double *right, double *bottom, double *left) {
    GLFMPlatformData *platformData = (GLFMPlatformData *) display->platformData;
    const int SDK_INT = platformData->app->activity->sdkVersion;
    if (SDK_INT < 28) {
        return false;
    }

    JNIEnv *jni = platformData->jniEnv;
    jobject decorView = glfm__getDecorView(platformData->app);
    if (!decorView) {
        return false;
    }

    jobject insets = glfm__callJavaMethod(jni, decorView, "getRootWindowInsets",
                                          "()Landroid/view/WindowInsets;", Object);
    (*jni)->DeleteLocalRef(jni, decorView);
    if (!insets) {
        return false;
    }

    jobject cutouts = glfm__callJavaMethod(jni, insets, "getDisplayCutout", "()Landroid/view/DisplayCutout;", Object);
    (*jni)->DeleteLocalRef(jni, insets);
    if (!cutouts) {
        return false;
    }

    *top = glfm__callJavaMethod(jni, cutouts, "getSafeInsetTop", "()I", Int);
    *right = glfm__callJavaMethod(jni, cutouts, "getSafeInsetRight", "()I", Int);
    *bottom = glfm__callJavaMethod(jni, cutouts, "getSafeInsetBottom", "()I", Int);
    *left = glfm__callJavaMethod(jni, cutouts, "getSafeInsetLeft", "()I", Int);

    (*jni)->DeleteLocalRef(jni, cutouts);
    return true;
}

static bool glfm__getSystemWindowInsets(GLFMDisplay *display, double *top, double *right, double *bottom, double *left) {
    GLFMPlatformData *platformData = (GLFMPlatformData *) display->platformData;
    const int SDK_INT = platformData->app->activity->sdkVersion;
    if (SDK_INT < 20) {
        return false;
    }

    JNIEnv *jni = platformData->jniEnv;
    jobject decorView = glfm__getDecorView(platformData->app);
    if (!decorView) {
        return false;
    }

    jobject insets = glfm__callJavaMethod(jni, decorView, "getRootWindowInsets",
                                          "()Landroid/view/WindowInsets;", Object);
    (*jni)->DeleteLocalRef(jni, decorView);
    if (!insets) {
        return false;
    }

    *top = glfm__callJavaMethod(jni, insets, "getSystemWindowInsetTop", "()I", Int);
    *right = glfm__callJavaMethod(jni, insets, "getSystemWindowInsetRight", "()I", Int);
    *bottom = glfm__callJavaMethod(jni, insets, "getSystemWindowInsetBottom", "()I", Int);
    *left = glfm__callJavaMethod(jni, insets, "getSystemWindowInsetLeft", "()I", Int);

    (*jni)->DeleteLocalRef(jni, insets);
    return true;
}

void glfmGetDisplayChromeInsets(GLFMDisplay *display, double *top, double *right, double *bottom,
                                double *left) {

    bool success;
    if (glfmGetDisplayChrome(display) == GLFMUserInterfaceChromeFullscreen) {
        success = glfm__getSafeInsets(display, top, right, bottom, left);
    } else {
        success = glfm__getSystemWindowInsets(display, top, right, bottom, left);
    }
    if (!success) {
        GLFMPlatformData *platformData = (GLFMPlatformData *) display->platformData;
        ARect windowRect = platformData->app->contentRect;
        ARect visibleRect = glfm__getWindowVisibleDisplayFrame(platformData, windowRect);
        if (visibleRect.right - visibleRect.left <= 0 || visibleRect.bottom - visibleRect.top <= 0) {
            *top = 0;
            *right = 0;
            *bottom = 0;
            *left = 0;
        } else {
            *top = visibleRect.top;
            *right = platformData->width - visibleRect.right;
            *bottom = platformData->height - visibleRect.bottom;
            *left = visibleRect.left;
        }
    }
}

void glfm__displayChromeUpdated(GLFMDisplay *display) {
    GLFMPlatformData *platformData = (GLFMPlatformData *) display->platformData;
    glfm__setFullScreen(platformData->app, display->uiChrome);
}

GLFMRenderingAPI glfmGetRenderingAPI(GLFMDisplay *display) {
    GLFMPlatformData *platformData = (GLFMPlatformData *) display->platformData;
    return platformData->renderingAPI;
}

bool glfmHasTouch(GLFMDisplay *display) {
    (void) display;
    // This will need to change, for say, TV apps
    return true;
}

void glfmSetMouseCursor(GLFMDisplay *display, GLFMMouseCursor mouseCursor) {
    (void) display;
    (void) mouseCursor;
    // Do nothing
}

void glfmSetMultitouchEnabled(GLFMDisplay *display, bool multitouchEnabled) {
    GLFMPlatformData *platformData = (GLFMPlatformData *) display->platformData;
    platformData->multitouchEnabled = multitouchEnabled;
}

bool glfmGetMultitouchEnabled(GLFMDisplay *display) {
    GLFMPlatformData *platformData = (GLFMPlatformData *) display->platformData;
    return platformData->multitouchEnabled;
}

GLFMProc glfmGetProcAddress(const char *functionName) {
    GLFMProc function = eglGetProcAddress(functionName);
    if (!function) {
        static void *handle = NULL;
        if (!handle) {
            handle = dlopen(NULL, RTLD_LAZY);
        }
        function = handle ? (GLFMProc) dlsym(handle, functionName) : NULL;
    }
    return function;
}

// MARK: Sensors

static const ASensor *glfm__getDeviceSensor(GLFMSensor sensor) {
    ASensorManager *sensorManager = ASensorManager_getInstance();
    switch (sensor) {
        case GLFMSensorAccelerometer:
            return ASensorManager_getDefaultSensor(sensorManager, ASENSOR_TYPE_ACCELEROMETER);
        case GLFMSensorMagnetometer:
            return ASensorManager_getDefaultSensor(sensorManager, ASENSOR_TYPE_MAGNETIC_FIELD);
        case GLFMSensorGyroscope:
            return ASensorManager_getDefaultSensor(sensorManager, ASENSOR_TYPE_GYROSCOPE);
        case GLFMSensorRotationMatrix:
            return ASensorManager_getDefaultSensor(sensorManager, ASENSOR_TYPE_ROTATION_VECTOR);
        default:
            return NULL;
    }
}

static void glfm__setAllRequestedSensorsEnabled(GLFMDisplay *display, bool enabledGlobally) {
    if (!display) {
        return;
    }
    GLFMPlatformData *platformData = (GLFMPlatformData *) display->platformData;
    for (int i = 0; i < GLFM_NUM_SENSORS; i++) {
        GLFMSensor sensor = (GLFMSensor) i;
        const ASensor *deviceSensor = glfm__getDeviceSensor(sensor);
        bool isNeededEnabled = display->sensorFuncs[i] != NULL;
        bool shouldEnable = enabledGlobally && isNeededEnabled;
        bool isEnabled = platformData->deviceSensorEnabled[i];
        if (!shouldEnable) {
            platformData->sensorEventValid[i] = false;
        }

        if (isEnabled == shouldEnable || deviceSensor == NULL) {
            continue;
        }
        if (platformData->sensorEventQueue == NULL) {
            ASensorManager *sensorManager = ASensorManager_getInstance();
            platformData->sensorEventQueue = ASensorManager_createEventQueue(sensorManager,
                                                                             ALooper_forThread(), LOOPER_ID_SENSOR_EVENT_QUEUE, NULL, NULL);
            if (!platformData->sensorEventQueue) {
                continue;
            }
        }
        if (shouldEnable && !isEnabled) {
            if (ASensorEventQueue_enableSensor(platformData->sensorEventQueue, deviceSensor) == 0) {
                int minDelay = ASensor_getMinDelay(deviceSensor);
                if (minDelay > 0) {
                    int delay = SENSOR_UPDATE_INTERVAL_MICROS;
                    if (delay < minDelay) {
                        delay = minDelay;
                    }
                    ASensorEventQueue_setEventRate(platformData->sensorEventQueue, deviceSensor, delay);
                }
                platformData->deviceSensorEnabled[i] = true;
            }
        } else if (!shouldEnable && isEnabled) {
            if (ASensorEventQueue_disableSensor(platformData->sensorEventQueue, deviceSensor) == 0) {
                platformData->deviceSensorEnabled[i] = false;
            }
        }
    }
}

bool glfmIsSensorAvailable(GLFMDisplay *display, GLFMSensor sensor) {
    (void) display;
    return glfm__getDeviceSensor(sensor) != NULL;
}

void glfm__sensorFuncUpdated(GLFMDisplay *display) {
    if (display) {
        GLFMPlatformData *platformData = (GLFMPlatformData *) display->platformData;
        glfm__setAllRequestedSensorsEnabled(display, platformData->animating);
    }
}

bool glfmIsHapticFeedbackSupported(GLFMDisplay *display) {
    /*
    Vibrator vibrator = (Vibrator)context.getSystemService(Context.VIBRATOR_SERVICE);
    return vibrator ? vibrator.hasVibrator() : false;
    */
    if (!display) {
        return false;
    }
    GLFMPlatformData *platformData = (GLFMPlatformData *) display->platformData;
    JNIEnv *jni = platformData->jniEnv;
    if ((*jni)->ExceptionCheck(jni)) {
        return false;
    }
    jclass contextClass = (*jni)->FindClass(jni, "android/content/Context");
    if (glfm__wasJavaExceptionThrown()) {
        return false;
    }
    jstring vibratorServiceString = glfm__getJavaStaticField(jni, contextClass, "VIBRATOR_SERVICE",
                                                             "Ljava/lang/String;", Object);
    if (!vibratorServiceString || glfm__wasJavaExceptionThrown()) {
        (*jni)->DeleteLocalRef(jni, contextClass);
        return false;
    }
    jobject vibratorService = glfm__callJavaMethodWithArgs(jni, platformData->app->activity->clazz,
                                                           "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;",
                                                           Object, vibratorServiceString);
    if (!vibratorService || glfm__wasJavaExceptionThrown()) {
        (*jni)->DeleteLocalRef(jni, vibratorServiceString);
        (*jni)->DeleteLocalRef(jni, contextClass);
        return false;
    }

    jboolean result = glfm__callJavaMethod(jni, vibratorService, "hasVibrator", "()Z", Boolean);
    (*jni)->DeleteLocalRef(jni, vibratorService);
    (*jni)->DeleteLocalRef(jni, vibratorServiceString);
    (*jni)->DeleteLocalRef(jni, contextClass);
    if (glfm__wasJavaExceptionThrown()) {
        return false;
    } else {
        return result;
    }
}

void glfmPerformHapticFeedback(GLFMDisplay *display, GLFMHapticFeedbackStyle style) {
    // decorView.performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP, flags);
    static const jint HapticFeedbackConstants_CONTEXT_CLICK = 6; // Light, API 23
    static const jint HapticFeedbackConstants_VIRTUAL_KEY = 1; // Medium
    static const jint HapticFeedbackConstants_LONG_PRESS = 0; // Heavy
    static const jint HapticFeedbackConstants_FLAG_IGNORE_VIEW_SETTING = 0x01;
    static const jint HapticFeedbackConstants_FLAG_IGNORE_GLOBAL_SETTING = 0x02;

    if (!display) {
        return;
    }
    GLFMPlatformData *platformData = (GLFMPlatformData *) display->platformData;
    JNIEnv *jni = platformData->jniEnv;
    if ((*jni)->ExceptionCheck(jni)) {
        return;
    }

    const int SDK_INT = platformData->app->activity->sdkVersion;
    jint defaultFeedbackConstant = HapticFeedbackConstants_LONG_PRESS;
    jint feedbackConstant;
    jint feedbackFlags = HapticFeedbackConstants_FLAG_IGNORE_VIEW_SETTING | HapticFeedbackConstants_FLAG_IGNORE_GLOBAL_SETTING;
    switch (style) {
        case GLFMHapticFeedbackLight:
        default:
            if (SDK_INT < 23) {
                feedbackConstant = HapticFeedbackConstants_VIRTUAL_KEY;
            } else {
                feedbackConstant = HapticFeedbackConstants_CONTEXT_CLICK;
            }
            break;
        case GLFMHapticFeedbackMedium:
            feedbackConstant = HapticFeedbackConstants_VIRTUAL_KEY;
            break;
        case GLFMHapticFeedbackHeavy:
            feedbackConstant = HapticFeedbackConstants_LONG_PRESS;
            break;
    }

    jobject decorView = glfm__getDecorView(platformData->app);
    if (!decorView) {
        return;
    }
    bool performed = glfm__callJavaMethodWithArgs(jni, decorView, "performHapticFeedback", "(II)Z", Boolean, feedbackConstant, feedbackFlags);
    if (!performed) {
        // Some devices (Samsung S8) don't support all constants
        glfm__callJavaMethodWithArgs(jni, decorView, "performHapticFeedback", "(II)Z", Boolean, defaultFeedbackConstant, feedbackFlags);
    }
    (*jni)->DeleteLocalRef(jni, decorView);
}

// MARK: Platform-specific functions

bool glfmIsMetalSupported(GLFMDisplay *display) {
    (void) display;
    return false;
}

void *glfmGetMetalView(GLFMDisplay *display) {
    (void) display;
    return NULL;
}

ANativeActivity *glfmAndroidGetActivity() {
    if (platformDataGlobal && platformDataGlobal->app) {
        return platformDataGlobal->app->activity;
    } else {
        return NULL;
    }
}

//gust

void glfmRequestDestroyApp() {
    if (platformDataGlobal && platformDataGlobal->app) {
        struct android_app *app = platformDataGlobal->app;
        GLFMPlatformData *platformData = (GLFMPlatformData *) app->userData;
        JNIEnv *jni = platformData->jniEnv;

//        // 方法1: 调用 Activity.finish()
//        glfm__callJavaMethod(jni, app->activity->clazz, "finish", "()V", Void);

        // 方法2: 调用 Activity.finishAndRemoveTask() (API 21+)
        if (app->activity->sdkVersion >= 21) {
            glfm__callJavaMethod(jni, app->activity->clazz, "finishAndRemoveTask", "()V", Void);
        } else {
            glfm__callJavaMethod(jni, app->activity->clazz, "finish", "()V", Void);
        }
//
//        // 方法3: 移动到后台
//        glfm__callJavaMethodWithArgs(jni, app->activity->clazz, "moveTaskToBack", "(Z)Z", Boolean, true);

    }

    // System.exit() in miniJVM only marks its Java threads as stopped. Returning
    // to the Android event loop after that leaves orientation, surface and SDK
    // callbacks able to enter a half-stopped VM. This is an explicit user exit,
    // so let Android remove the task and let the OS reclaim the process image.
    _exit(0);
}

JNIEXPORT jboolean JNICALL Java_org_minijvm_activity_JvmNativeActivity_onStringInput(JNIEnv *env, jobject jobj, jstring s) {
    int down = 0;
    if (platformDataGlobal && platformDataGlobal->app) {
        const char *rawString = (*env)->GetStringUTFChars(env, s, 0);
        if (platformDataGlobal->display && platformDataGlobal->display->charFunc) {
            platformDataGlobal->display->charFunc(platformDataGlobal->display, rawString, 0);
            down = 1;
        }
        (*env)->ReleaseStringUTFChars(env, s, rawString);
    }
    return down;
}


const char *glfmGetResRoot() {
    ANativeActivity *activity = glfmAndroidGetActivity();
    const char *expath = activity->externalDataPath;
    return expath;
}

const char *glfmGetSaveRoot() {

    return glfmGetResRoot();
}

#define ANDROID_BUNDLE_ID_MAX_LEN 256
static char android_bundle_id[ANDROID_BUNDLE_ID_MAX_LEN] = {0};

const char *glfmGetBundleId() {
    if (!android_bundle_id[0] && platformDataGlobal && platformDataGlobal->app) {
        struct android_app *app = platformDataGlobal->app;
        GLFMPlatformData *platformData = (GLFMPlatformData *) app->userData;
        JNIEnv *jni = platformData->jniEnv;
        jstring packageName = glfm__callJavaMethod(
                jni,
                app->activity->clazz,
                "getPackageName",
                "()Ljava/lang/String;",
                Object);
        if (packageName && !glfm__wasJavaExceptionThrown()) {
            const char *rawString = (*jni)->GetStringUTFChars(jni, packageName, 0);
            if (rawString) {
                size_t len = strlen(rawString);
                if (len >= ANDROID_BUNDLE_ID_MAX_LEN) {
                    len = ANDROID_BUNDLE_ID_MAX_LEN - 1;
                }
                memcpy(android_bundle_id, rawString, len);
                android_bundle_id[len] = 0;
                (*jni)->ReleaseStringUTFChars(jni, packageName, rawString);
            }
            (*jni)->DeleteLocalRef(jni, packageName);
        }
    }
    return android_bundle_id;
}

const char *getClipBoardContent() {
    struct android_app *app = platformDataGlobal->app;
    GLFMPlatformData *platformData = (GLFMPlatformData *) app->userData;
    JNIEnv *jni = platformData->jniEnv;
    if ((*jni)->ExceptionCheck(jni)) {
        (*jni)->ExceptionDescribe(jni);
        (*jni)->ExceptionClear(jni);
        return NULL;
    }
    jstring jstr = glfm__callJavaMethod(jni, app->activity->clazz, "getClipBoardContent",
                                        "()Ljava/lang/String;", Object);
    if (jstr) {
        const char *rawString = (*jni)->GetStringUTFChars(jni, jstr, 0);

        //copy str to mem cache
        if (platformDataGlobal->clipBoardStr) {
            free(platformDataGlobal->clipBoardStr);
            platformDataGlobal->clipBoardStr = NULL;
        }
        int size = strlen(rawString) + 1;
        platformDataGlobal->clipBoardStr = malloc(size);
        memcpy(platformDataGlobal->clipBoardStr, rawString, size);
        platformDataGlobal->clipBoardStr[size] = 0;

        (*jni)->ReleaseStringUTFChars(jni, jstr, rawString);
        (*jni)->DeleteLocalRef(jni, jstr);
    } else {
        platformDataGlobal->clipBoardStr = NULL;
    }
    return platformDataGlobal->clipBoardStr;
}

void setClipBoardContent(const char *str) {
    struct android_app *app = platformDataGlobal->app;
    GLFMPlatformData *platformData = (GLFMPlatformData *) app->userData;
    JNIEnv *jni = platformData->jniEnv;

    jstring jstr = (*jni)->NewStringUTF(jni, str);

    glfm__callJavaMethodWithArgs(jni, app->activity->clazz, "setClipBoardContent",
                                 "(Ljava/lang/String;)V", Void, jstr);
    (*jni)->DeleteLocalRef(jni, jstr);
    glfm__clearJavaException()
}

void pickPhotoAlbum(GLFMDisplay *display, int uid, int type) {
    struct android_app *app = platformDataGlobal->app;
    GLFMPlatformData *platformData = (GLFMPlatformData *) app->userData;
    JNIEnv *jni = platformData->jniEnv;

    glfm__callJavaMethodWithArgs(jni, app->activity->clazz, "pickFromAlbum",
                                 "(II)V", Void, uid, type);
    glfm__clearJavaException()
}

void pickPhotoCamera(GLFMDisplay *display, int uid, int type) {
    struct android_app *app = platformDataGlobal->app;
    GLFMPlatformData *platformData = (GLFMPlatformData *) app->userData;
    JNIEnv *jni = platformData->jniEnv;

    glfm__callJavaMethodWithArgs(jni, app->activity->clazz, "pickFromCamera",
                                 "(II)V", Void, uid, type);
    glfm__clearJavaException()
}

void
imageCrop(GLFMDisplay *display, int uid, const char *uri, int x, int y, int width, int height) {
    struct android_app *app = platformDataGlobal->app;
    GLFMPlatformData *platformData = (GLFMPlatformData *) app->userData;
    JNIEnv *jni = platformData->jniEnv;

    jstring jstr = (*jni)->NewStringUTF(jni, uri);
    glfm__callJavaMethodWithArgs(jni, app->activity->clazz, "imageCrop",
                                 "(ILjava/lang/String;IIII)V", Void, uid, jstr, x, y, width, height);
    (*jni)->DeleteLocalRef(jni, jstr);
    glfm__clearJavaException()
}


JNIEXPORT void JNICALL
Java_org_minijvm_activity_JvmNativeActivity_onPhotoPicked(JNIEnv *env, jclass type, jint uid_,
                                                          jstring path_, jbyteArray data_) {
    const char *path = (*env)->GetStringUTFChars(env, path_, 0);
    jbyte *data = NULL;
    int len = 0;
    if (data_) {
        data = (*env)->GetByteArrayElements(env, data_, NULL);
        len = (*env)->GetArrayLength(env, data_);
    }
    //
    if (platformDataGlobal && platformDataGlobal->app) {
        if (platformDataGlobal->display && platformDataGlobal->display->charFunc) {
            platformDataGlobal->display->pickerFunc(platformDataGlobal->display, uid_, path, data,
                                                    len);
        }
    }

    (*env)->ReleaseStringUTFChars(env, path_, path);
    if (data)(*env)->ReleaseByteArrayElements(env, data_, data, 0);
}

#define ANDROID_UUID_MAX_LEN  128
static char android_uuid[ANDROID_UUID_MAX_LEN] = {0};

const char *glfmGetUUID() {
    if (!strlen(android_uuid)) {
        //String uniqueID = java.util.UUID.randomUUID().toString();
        struct android_app *app = platformDataGlobal->app;
        GLFMPlatformData *platformData = (GLFMPlatformData *) app->userData;
        JNIEnv *jni = platformData->jniEnv;

        jclass clazz = (*jni)->FindClass(jni, "java/util/UUID");
        jobject UUID = glfm__callStaticJavaMethod(jni, clazz, "randomUUID", "()Ljava/util/UUID;",
                                                  Object);
        jstring uuidStr = glfm__callJavaMethod(jni, UUID, "toString", "()Ljava/lang/String;",
                                               Object);
        const char *rawString = (*jni)->GetStringUTFChars(jni, uuidStr, 0);
        int len = strlen(rawString);
        if (len > ANDROID_UUID_MAX_LEN) {
            len = ANDROID_UUID_MAX_LEN - 1;
        }
        memcpy(android_uuid, rawString, len);
        android_uuid[len] = 0;
        (*jni)->DeleteLocalRef(jni, clazz);
        (*jni)->DeleteLocalRef(jni, UUID);
        (*jni)->ReleaseStringUTFChars(jni, uuidStr, rawString);
        (*jni)->DeleteLocalRef(jni, uuidStr);
    }
    return android_uuid;
}

const char *getOsName() {
    return "Android";
}

void getOsLanguage(char *buf, int bufSize) {
    struct android_app *app = platformDataGlobal->app;
    GLFMPlatformData *platformData = (GLFMPlatformData *) app->userData;
    JNIEnv *jni = platformData->jniEnv;

    jclass localeClass = (*jni)->FindClass(jni, "java/util/Locale");

    // 获取 getDefault() 方法
    // 调用 getDefault() 方法获取默认 Locale 对象
    jobject localeObject = glfm__callStaticJavaMethod(jni, localeClass, "getDefault", "()Ljava/util/Locale;", Object);
    // 获取 getLanguage() 方法
    // 调用 getLanguage() 方法获取语言代码
    jstring language = glfm__callJavaMethod(jni, localeObject, "getLanguage", "()Ljava/lang/String;", Object);
    const char *rawString = (*jni)->GetStringUTFChars(jni, language, 0);
    int len = strlen(rawString);
    if (len > bufSize) {
        len = bufSize - 1;
    }
    memcpy(buf, rawString, len);
    buf[len] = 0;
    (*jni)->DeleteLocalRef(jni, localeClass);
    (*jni)->DeleteLocalRef(jni, localeObject);
    (*jni)->ReleaseStringUTFChars(jni, language, rawString);
    (*jni)->DeleteLocalRef(jni, language);
}

void *playVideo(GLFMDisplay *display, char *cpath, char *mimeType) {

    if (display) {
        //cpath = "http://vfx.mtime.cn/Video/2019/02/04/mp4/190204084208765161.mp4";
        if (!mimeType) {
            mimeType = "video/mp4";
        }

        struct android_app *app = platformDataGlobal->app;
        GLFMPlatformData *platformData = (GLFMPlatformData *) app->userData;
        JNIEnv *jni = platformData->jniEnv;

        jstring jstr = (*jni)->NewStringUTF(jni, cpath);
        jstring jstrMime = (*jni)->NewStringUTF(jni, mimeType);
        glfm__callJavaMethodWithArgs(jni, app->activity->clazz, "playVideo",
                                     "(Ljava/lang/String;Ljava/lang/String;)J", Long, jstr, jstrMime);
        (*jni)->DeleteLocalRef(jni, jstr);
        (*jni)->DeleteLocalRef(jni, jstrMime);
        glfm__clearJavaException()
    }
}


void startVideo(GLFMDisplay *display, void *panel) {

}

void pauseVideo(GLFMDisplay *display, void *panel) {

}

void stopVideo(GLFMDisplay *display, void *panel) {

}

int openOtherApp(const char *curl, const char *more, int detectAppInstalled) {
    struct android_app *app = platformDataGlobal->app;
    GLFMPlatformData *platformData = (GLFMPlatformData *) app->userData;
    JNIEnv *jni = platformData->jniEnv;

    jstring jstrUrl = (*jni)->NewStringUTF(jni, curl);
    if (!more)more = "";
    jstring jstrMore = (*jni)->NewStringUTF(jni, more);

    glfm__callJavaMethodWithArgs(jni, app->activity->clazz, "openOtherApp",
                                 "(Ljava/lang/String;Ljava/lang/String;I)I", Int, jstrUrl, jstrMore, detectAppInstalled);
    (*jni)->DeleteLocalRef(jni, jstrUrl);
    (*jni)->DeleteLocalRef(jni, jstrMore);
    glfm__clearJavaException()
}


void remoteMethodCallImpl(JNIEnv *jni, const char *inJsonStr, Utf8String *outJsonStr) {
    struct android_app *app = platformDataGlobal->app;

    jstring jstrIn = (*jni)->NewStringUTF(jni, inJsonStr);

    jstring retStr = glfm__callJavaMethodWithArgs(jni, app->activity->clazz, "remoteMethodCall",
                                                  "(Ljava/lang/String;)Ljava/lang/String;", Object, jstrIn);
    if (retStr != NULL) {
        const char *rawString = (*jni)->GetStringUTFChars(jni, retStr, 0);
        utf8_append_c(outJsonStr, rawString);
    }
    (*jni)->DeleteLocalRef(jni, jstrIn);
    (*jni)->DeleteLocalRef(jni, retStr);
    glfm__clearJavaException()
}

/**
 * 如果调用这个的线程是非android线程，需要attach 到 android的 jvm上
 * @param inJsonStr
 * @param outJsonStr
 */

void remoteMethodCall(const char *inJsonStr, Utf8String *outJsonStr) {
    struct android_app *app = platformDataGlobal->app;
    GLFMPlatformData *platformData = (GLFMPlatformData *) app->userData;
    JNIEnv *jni;

    JavaVM *jvm = app->activity->vm;
    JNIEnv *env;
    jint result = (*jvm)->GetEnv(jvm, (void **) &env, JNI_VERSION_1_6);

    if (result != JNI_OK) {
        if ((*jvm)->AttachCurrentThread(jvm, &jni, NULL) == 0) {
            remoteMethodCallImpl(jni, inJsonStr, outJsonStr);
            (*jvm)->DetachCurrentThread(jvm);
        } else {
            glfm__clearJavaException()
            printf("remoteMethodCall failed: thread can not attach to jvm\n");
        }
    } else {
        GLFMPlatformData *platformData = (GLFMPlatformData *) app->userData;
        JNIEnv *jni = platformData->jniEnv;
        remoteMethodCallImpl(jni, inJsonStr, outJsonStr);
    }
}

void buyAppleProductById(GLFMDisplay *display, const char *cproductID, const char *base64HandleScript) {
    printf("buyAppleProductById can't call on android\n");
}

void buyAppleProductByIdWithOrder(GLFMDisplay *display, const char *cproductID, const c8 *corderUUID, const char *base64HandleScript) {
    printf("buyAppleProductById can't call on android\n");
}

JNIEXPORT void JNICALL
Java_org_minijvm_activity_JvmNativeActivity_onKeyboardHeightChanged(JNIEnv *env, jobject thiz, jboolean jvisible, jint jheight) {
    if (platformDataGlobal && platformDataGlobal->display) {
        bool visible = jvisible;

        if (platformDataGlobal->keyboardVisible != visible || (visible && platformDataGlobal->keyboardHeight != jheight)) {
            platformDataGlobal->keyboardVisible = visible;
            platformDataGlobal->keyboardHeight = jheight;

            if (platformDataGlobal->display->keyboardVisibilityChangedFunc) {
                int screenWidth, screenHeight;
                glfmGetDisplaySize(platformDataGlobal->display, &screenWidth, &screenHeight);

                double kbdX, kbdY, kbdW, kbdH;

                if (visible) {
                    kbdX = 0;
                    kbdY = screenHeight - jheight;
                    kbdW = screenWidth;
                    kbdH = jheight;
                    platformDataGlobal->keyboardFrame = (ARect) {(int) kbdX, (int) kbdY, (int) (kbdX + kbdW), (int) (kbdY + kbdH)};
                } else {
                    kbdX = kbdY = kbdW = kbdH = 0;
                    platformDataGlobal->keyboardFrame = (ARect) {0, 0, 0, 0};
                }

                platformDataGlobal->display->keyboardVisibilityChangedFunc(platformDataGlobal->display,
                                                                           visible,
                                                                           kbdX, kbdY, kbdW, kbdH);
                platformDataGlobal->refreshRequested = true;
            }
        }
    }
}

JNIEXPORT void JNICALL
Java_org_minijvm_activity_JvmNativeActivity_onNativeKey(JNIEnv *env, jobject thiz, jint key_code, jint count) {
    if (platformDataGlobal && platformDataGlobal->display && platformDataGlobal->display->keyFunc) {
        // We only handle backspace from the text watcher for now
        GLFMKey key = GLFMKeyBackspace;
        for (int i = 0; i < count; i++) {
            platformDataGlobal->display->keyFunc(platformDataGlobal->display, key, GLFMKeyActionPressed, 0);
            platformDataGlobal->display->keyFunc(platformDataGlobal->display, key, GLFMKeyActionReleased, 0);
        }
    }
}

// Helper to convert Android key code to GLFMKey
static GLFMKey glfm__android_key_to_glfm_key(int32_t aKeyCode) {
    switch (aKeyCode) {
        case AKEYCODE_DEL:
            return GLFMKeyBackspace;
        case AKEYCODE_TAB:
            return GLFMKeyTab;
        case AKEYCODE_ENTER:
            return GLFMKeyEnter;
        case AKEYCODE_DPAD_CENTER:
            return GLFMKeyEnter;
        case AKEYCODE_ESCAPE:
            return GLFMKeyEscape;
        case AKEYCODE_SPACE:
            return GLFMKeySpace;
        case AKEYCODE_PAGE_UP:
            return GLFMKeyPageUp;
        case AKEYCODE_PAGE_DOWN:
            return GLFMKeyPageDown;
        case AKEYCODE_MOVE_END:
            return GLFMKeyEnd;
        case AKEYCODE_MOVE_HOME:
            return GLFMKeyHome;
        case AKEYCODE_DPAD_LEFT:
            return GLFMKeyLeft;
        case AKEYCODE_DPAD_UP:
            return GLFMKeyUp;
        case AKEYCODE_DPAD_RIGHT:
            return GLFMKeyRight;
        case AKEYCODE_DPAD_DOWN:
            return GLFMKeyDown;
        case AKEYCODE_FORWARD_DEL:
            return GLFMKeyDelete;
        case AKEYCODE_BACK:
            return GLFMKeyNavBack;
        case AKEYCODE_MENU:
            return GLFMKeyNavMenu;
        default:
            if (aKeyCode >= AKEYCODE_0 && aKeyCode <= AKEYCODE_9) {
                return (GLFMKey) (aKeyCode - AKEYCODE_0 + '0');
            } else if (aKeyCode >= AKEYCODE_A && aKeyCode <= AKEYCODE_Z) {
                return (GLFMKey) (aKeyCode - AKEYCODE_A + 'A');
            } else {
                return (GLFMKey) 0;
            }
    }
}

// Helper to convert Android meta state to GLFM modifiers
static int glfm__android_meta_to_glfm_modifiers(jint metaState) {
    int modifiers = 0;
    if (metaState & AMETA_SHIFT_ON) { modifiers |= GLFMKeyModifierShift; }
    if (metaState & AMETA_CTRL_ON) { modifiers |= GLFMKeyModifierCtrl; }
    if (metaState & AMETA_ALT_ON) { modifiers |= GLFMKeyModifierAlt; }
    if (metaState & AMETA_META_ON) { modifiers |= GLFMKeyModifierMeta; }
    return modifiers;
}

JNIEXPORT void JNICALL
Java_org_minijvm_activity_JvmNativeActivity_onNativeSpecialKey(JNIEnv *env, jobject thiz, jint key_code, jint action, jint modifiers) {
    if (platformDataGlobal && platformDataGlobal->display && platformDataGlobal->display->keyFunc) {
        GLFMKey glfmKey = glfm__android_key_to_glfm_key(key_code);
        if (glfmKey == 0) {
            return;
        }

        GLFMKeyAction glfmAction;
        // In Java, KeyEvent.ACTION_DOWN = 0; ACTION_UP = 1;
        // In GLFM, GLFMKeyActionReleased = 0; GLFMKeyActionPressed = 1;
        // They are reversed.
        if (action == 0) { // ACTION_DOWN
            glfmAction = GLFMKeyActionPressed;
        } else if (action == 1) { // ACTION_UP
            glfmAction = GLFMKeyActionReleased;
        } else {
            return; // Ignore other actions
        }

        int glfmModifiers = glfm__android_meta_to_glfm_modifiers(modifiers);

        platformDataGlobal->display->keyFunc(platformDataGlobal->display, glfmKey, glfmAction, glfmModifiers);
    }
}

// MARK: - Screen Control functions

void glfmSetScreenSaverEnabled(GLFMDisplay *display, bool enabled) {
    if (!display || !platformDataGlobal) {
        return;
    }

    GLFMPlatformData *platformData = (GLFMPlatformData *) display->platformData;
    if (!platformData) {
        return;
    }

    platformData->screenSaverEnabled = enabled;

    struct android_app *app = platformData->app;
    JNIEnv *jni = platformData->jniEnv;

    glfm__callJavaMethodWithArgs(jni, app->activity->clazz, "setScreenSaver", "(Z)V", Void, (jboolean) enabled);

    glfm__clearJavaException();
}

bool glfmIsScreenSaverEnabled(GLFMDisplay *display) {
    if (!display || !platformDataGlobal) {
        return true; // Default
    }

    GLFMPlatformData *platformData = (GLFMPlatformData *) display->platformData;
    if (!platformData) {
        return true; // Default
    }

    return platformData->screenSaverEnabled;
}

void glfmSetScreenBrightness(GLFMDisplay *display, float brightness) {
    if (!display || !platformDataGlobal) {
        return;
    }

    GLFMPlatformData *platformData = (GLFMPlatformData *) display->platformData;
    if (!platformData) {
        return;
    }

    if (brightness != -1) {
        // Clamp brightness to valid range
        if (brightness < 0.0f) brightness = 0.0f;
        if (brightness > 1.0f) brightness = 1.0f;
    }

    platformData->screenBrightness = brightness;

    struct android_app *app = platformData->app;
    JNIEnv *jni = platformData->jniEnv;

    glfm__callJavaMethodWithArgs(jni, app->activity->clazz, "setScreenBrightness", "(F)V", Void, (jfloat) brightness);

    glfm__clearJavaException();
}

float glfmGetScreenBrightness(GLFMDisplay *display) {
    if (!display || !platformDataGlobal) {
        return -1.0f; // Default: use system brightness
    }

    GLFMPlatformData *platformData = (GLFMPlatformData *) display->platformData;
    if (!platformData) {
        return -1.0f; // Default: use system brightness
    }

    return platformData->screenBrightness;
}

#endif  //GLFM_PLATFORM_ANDROID
