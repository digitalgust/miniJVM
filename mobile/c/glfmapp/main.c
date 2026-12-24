// Example app that draws a triangle. The triangle can be moved via touch or keyboard arrow keys.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <locale.h>
#include "glfm.h"


#define FILE_COMPAT_ANDROID_ACTIVITY glfmAndroidGetActivity()


#include "jvm.h"
#include "jvm_util.h"
#include "media.h"

#ifdef NDEBUG
#define LOG_DEBUG(...) do { } while (0)
#else
#if defined(GLFM_PLATFORM_ANDROID)
#define LOG_DEBUG(...) __android_log_print(ANDROID_LOG_INFO, "GLFM", __VA_ARGS__)
#else
#define LOG_DEBUG(...) do { } while (0)
#endif
#endif

extern void JNI_OnLoad_mini(MiniJVM *jvm);
extern void JNI_OnUnload_mini(MiniJVM *jvm);
static GLFMDisplay *glfm_display;

static void register_display(GLFMDisplay *display) {
    Runtime *runtime = getRuntimeCurThread(&jnienv);
    if (!runtime) return;
    refers.gc->callback_scope(runtime, 1);
    glfm_display = display;
    push_long(runtime->stack, (s64)(intptr_t)display);
    call_method(refers.jvm, "org/mini/glfm/GlfmCallBackImpl", "glinit", "(J)V", runtime);
    refers.gc->callback_scope(runtime, 0);
}


// Main entry point
void glfmMain(GLFMDisplay *display) {
    // Reattach the Java singleton without creating another VM.
    if (refers.jvm) {
        if (get_jvm_state(refers.jvm) == JVM_STATUS_RUNNING) register_display(display);
        return;
    }
    setlocale(LC_ALL, "");
    //
    jvm_init_mem_alloc();

    //init refers ,the globle var
    memset(&refers, 0, sizeof(GlobeRefer));

    Utf8String *bootclasspath = utf8_create();
    utf8_append_c(bootclasspath, glfmGetResRoot());
    utf8_append_c(bootclasspath, "/resfiles/minijvm_rt.jar:");
    Utf8String *classpath = utf8_create();
    utf8_append_c(classpath, glfmGetResRoot());
    utf8_append_c(classpath, "/resfiles/glfm_gui.jar:");
    utf8_append_c(classpath, glfmGetResRoot());
    utf8_append_c(classpath, "/resfiles/xgui.jar:");
    //jvm_printf("%s\n",utf8_cstr(classpath));

    refers.jvm = jvm_create();
    if(!refers.jvm){
        jvm_printf("[ERROR] jvm create error.\n");
        return;
    }
    refers.jvm->jdwp_enable = 0; //set to 1 if enable jdwp for java debug
    refers.jvm->jdwp_suspend_on_start = 0;
    s32 ret = jvm_init(refers.jvm, utf8_cstr(bootclasspath), utf8_cstr(classpath));
    if(ret){
        jvm_printf("[ERROR] jvm init error.\n");
        return ;
    }
    JNI_OnLoad_mini(refers.jvm);
    sys_properties_set_c(refers.jvm, "glfm.res.root",glfmGetResRoot());
    sys_properties_set_c(refers.jvm, "glfm.save.root", glfmGetSaveRoot());
    sys_properties_set_c(refers.jvm, "app.bundle.id", glfmGetBundleId());
    sys_properties_set_c(refers.jvm, "uuid", glfmGetUUID());
    sys_properties_set_c(refers.jvm, "os.name", getOsName());
    c8 cbuf[32];
    getOsLanguage(cbuf, sizeof(cbuf));
    Utf8String *buf=utf8_create_c(cbuf);
    utf8_replace_c(buf, "-", "_");
    s32 i = utf8_indexof_c(buf, "_");
    if (i > 0) {
        utf8_substring(buf, 0, i);
    }
    sys_properties_set_c(refers.jvm, "user.language", utf8_cstr(buf));

    utf8_destroy(buf);
    utf8_destroy(classpath);
    utf8_destroy(bootclasspath);
    register_display(display);
}

void glfmDestroy(GLFMDisplay *display){
    if (!refers.jvm || display != glfm_display) return;
    JNI_OnUnload_mini(refers.jvm);
    jvm_destroy(refers.jvm);
    refers.jvm = NULL;
    glfm_display = NULL;

    jvm_destroy_mem_alloc();

}
