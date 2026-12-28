![](/doc/img/mini_jvm_64.png)
<img src="https://github.com/digitalgust/miniJVM/actions/workflows/github-actions-demo.yml/badge.svg"/>
<a href="https://discord.gg/Gy7wqkdTzz"><img src="https://img.shields.io/discord/1501437740968054875?label=discord&logo=discord&style=flat-square" alt="discord"></a>
<span id="linkhome"/>    

[DeepWiki miniJVM Documentation](https://deepwiki.com/digitalgust/miniJVM)

# miniJVM

Build iOS and Android apps in Java with a cross-platform, lightweight Java Virtual Machine. Run the same Java code on mobile and desktop with small binaries and a low memory footprint.

- [Features](#linkfeatures)
- [Architecture](#linkarch)
- [Build for iOS/Android](#linkbuildmobile)
- [Build for Windows/Linux/macOS](#linkbuilddesktop)
- [How to debug source](#linkdebug)
- [Using miniJVM in a project](#linkembed)
- [Documentation](https://github.com/digitalgust/miniJVM/tree/master/doc/api.md)
- [License](#linklicense)

<span id="linkfeatures"/>

## Features

* Builds on iOS, Android, mingw-w64 (32/64-bit), MSVC (32/64-bit), macOS, and Linux
* No external dependencies
* Minimal memory footprint
* Small binaries and an embeddable JVM
* Minimal bootstrap class library (not a full JDK 8 implementation)
* Supports full Java 8 source compilation and compiler self-hosting through [janino-continue](https://github.com/digitalgust/janino-continue), subject to the APIs available in miniJVM's minimal class library
* JIT support
* Low-latency Java garbage collection
* Remote debugging via JDWP
* Option to translate miniJVM classes to C for faster execution

<span id="linkmobilefeatures"/>

## iOS/Android Platform Extended Features

* OpenGL ES 3.0
* Swing-like GUI library with HTML-style XML layout
* Audio/video playback and capture
* Photo capture from camera or album
* Save and load files on the device
* Desktop-compatible API so apps can run on desktop as well

## miniJVM on the Web

miniJVM on the web, built by Starcommander. [Source](https://github.com/Starcommander/miniJVM)
[Web demo](https://java-on-web.org/examples/)

<span id="linkdemo"/>

## miniJVM GUI Demos

<div align=center><img width="112" height="199" src="https://raw.githubusercontent.com/digitalgust/miniJVM/master/doc/img/demo.gif"/></div>

<div align=center><img width="400" height="240" src="https://raw.githubusercontent.com/digitalgust/miniJVM/master/doc/img/game.gif"/></div>

* Instant messaging app demo - [Source](https://github.com/digitalgust/BiBiX)
* 3D game app demo - [Source](https://github.com/digitalgust/g3d)

<span id="linkarch"/>

## Architecture

<div align=center><img width="540" height="350" src="https://raw.githubusercontent.com/digitalgust/miniJVM/master/doc/img/arch.png"/></div>

<span id="linkchangelog"/>

## Changelog

- 2026.03 Added a profiling performance monitoring page to observe real-time execution time for each JVM method call.
- 2023.09 Reworked GLFW and GLFM graphics JNI bindings; moved GUI Java classes to the `xgui` package.
- 2022.11 Added documentation.
- 2021.03 Added the `j2c` module, which converts miniJVM Java source to C and builds native apps for desktop and mobile.
- 2020.12 Added build scripts and released v2.1.
- 2020.10 Refactored source and removed binaries from the repository.
- 2020.10 Added HTTPS support.
- 2020.03 Added XML layout for the GUI system; fixed JDWP debugging for JetBrains IDEs.
- 2019.12 Integrated the cross-platform AWTK UI system - see [awtk-minijvm](https://github.com/digitalgust/miniJVM/tree/master/desktop/awtk_gui).
- 2019.12 Enabled JIT based on the SLJIT project.
- 2019.10 JIT in development.
- 2018.12 Optimized performance.
- 2017.09 Project started.

<span id="linkbuildmobile"/>

## Build for iOS/Android

Write Java code once and run it on iOS, Android, macOS, Windows, and Linux.
The required JARs are not prebuilt, so build them first.
Preferred IDEs: Eclipse, NetBeans, or JetBrains IntelliJ IDEA.

1. Run **/binary/build_jar.sh** or **/binary/build_jar.bat** to generate JARs.
   Alternatively:

   - Build the Maven project in `/minijvm/java`, then copy the output to **/mobile/assets/resfiles/minijvm_rt.jar**
   - Build the Maven project in `/mobile/java/glfm_gui`, then copy the output to **/mobile/assets/resfiles/glfm_gui.jar**
   - Build the Maven project in `/mobile/java/ExApp`, then copy the output to **/mobile/assets/resfiles/ExApp.jar**
   - Optionally modify **/mobile/java/ExApp/src/main/java/test/MyApp.java**; add resources to **/mobile/java/ExApp/src/main/resource/res/** (audio, images, etc.); configure **/mobile/java/ExApp/src/main/config.txt** for icon, version, boot class, and other app settings.

2. In Xcode, open **/mobile/iosapp**; configure your developer account in Signing & Capabilities; build and install to a device; then verify the app before running it (Settings -> General -> Device Management -> {developer account} -> Verify App -> Trust).
3. In Android Studio, open **/mobile/androidapp** and build/install to an Android device.
4. AppManager starts and runs:

<div align=center><img width="340" height="250" src="https://raw.githubusercontent.com/digitalgust/miniJVM/master/doc/img/appmgr.png"/></div>

<span id="linkbuilddesktop"/>

## Build for Windows/Linux/macOS

1. Run **/binary/build_jar.sh** or **/binary/build_jar.bat** to generate JARs.
   Alternatively:
   - Build Java bootstrap classes in **/minijvm/java**; build the JAR with Maven and copy it to `/binary/lib/minijvm_rt.jar`
   - Build GUI classes in **/desktop/glfw_gui/java**; build the JAR with Maven and copy it to `/binary/libex/glfw_gui.jar`
   - Build console test classes in **/test/minijvm_test**; build the JAR with Maven and copy it to `/binary/libex/minijvm_test.jar`
   - Build GUI test app classes in **/mobile/java/ExApp**; build the JAR with Maven and copy it to `/binary/{platform}/apps/ExApp.jar`

2. Run **/binary/build_mac_linux.sh**, **/binary/build_wini686.bat**, or **/binary/build_winx64.bat** to generate binaries.
   Alternatively:
   - Build the GUI JNI C dynamic library in `/desktop/glfw_gui/c` with CMake
   - Build miniJVM in `/minijvm/c` with CMake

3. Run the test script: `/binary/{platform}/test.sh` or `test.bat`.

<span id="linkdebug"/>

## How to Debug Source

### Debug Java code with JDWP

The same binary supports normal execution and JDWP debugging. miniJVM selects the interpreter at startup. JDWP is off by default. Enabling it disables JIT compilation for the entire session, even when no debugger is connected.

**Desktop**

From the platform directory under `binary`, run the following command with your application JAR and main class. On Windows, use `mini_jvm.exe`.

```sh
./mini_jvm '-agentlib:jdwp=transport=dt_socket,server=y,suspend=y,address=127.0.0.1:5005' -bootclasspath ../lib/minijvm_rt.jar -cp app.jar com.example.Main
```

Open the matching Java sources in your IDE and attach a remote JVM debugger to `127.0.0.1` on port `5005`. Set breakpoints and resume execution.

- Use `suspend=y` to wait for the debugger at startup. Use `suspend=n` to run immediately and attach or reconnect later.
- The launcher also accepts `-Xrunjdwp:` in place of `-agentlib:jdwp=`. Both use the built-in socket server with `transport=dt_socket,server=y`.
- For local debugging, specify `127.0.0.1` explicitly. The shorthand `-Xdebug` uses the default port `5005` and listens on all IPv4 interfaces.

**Android, iOS and embedded applications**

Set `jvm->jdwp_enable = 1` before initializing the VM. Set `jvm->jdwp_suspend_on_start = 1` to wait for a debugger, or leave it at `0` to start immediately. The [mobile launcher](mobile/c/glfmapp/main.c) uses `refers.jvm` for these settings. Attach to the device's reachable IP address on port `5005`.

**Build migration**

Remove `-DMINI_JVM_ENABLE_JDWP=OFF` or `=ON` from existing CMake commands. The build-time switch has been removed. To keep debugging disabled, omit the desktop debug options or leave `jdwp_enable` at `0`. The separate `-DMINI_JVM_ENABLE_JIT=OFF` option still builds an interpreter-only VM.

### Debug the native interpreter

[interpreter.c](minijvm/c/jvm/interpreter.c) includes [interpreter_body.inc](minijvm/c/jvm/interpreter_body.inc) twice to build `execute_normal` and `execute_debug` from one set of bytecode handlers. Keep the files together in custom builds and compile only the `.c` file.

Use a native Debug build with symbols and optimizations disabled. Set a breakpoint on an executable line in `interpreter_body.inc`, such as `switch (opcode)`. A shared line can resolve to two breakpoint locations. Check the current function in the call stack to identify the active interpreter. You can step through the handlers and inspect `pc`, `sp` and `opcode` in either mode.

## Profiling

Use the built-in profiling page to monitor method execution cost in real time.
The following methods also apply to all platforms, including iOS and Android devices or emulators.

1. Enable profiling in `jvm.h`:

   ```c
   #define _JVM_DEBUG_METHOD_PROFILE 1
   ```

2. Rebuild miniJVM.
3. Run miniJVM, then open `Settings -> Developer Options -> Enable LAN Web Server`.
4. Your browser opens automatically at [http://localhost:18088/](http://localhost:18088/).
5. On this web page:
   - You can upload plugin apps.
   - You can click **VM infomation** (VM Information) to open the profiling page.

### Profiling Page Features

- View the top 200 methods by execution time.
- Click a method to set a call-time threshold. If a call exceeds this threshold, miniJVM saves a call snapshot.
- Open **SlowCallTree** to inspect saved snapshots and expand the call stack.
- Dump the current heap memory, download the dump file, and open it in VisualVM to analyze memory usage.
- View runtime VM information, including garbage collector activity; data refreshes every 5 seconds.

<div align=center><img width="540" height="350" src="https://raw.githubusercontent.com/digitalgust/miniJVM/master/doc/img/profile.png"/></div>

## Projects Based on miniJVM

- [Awtk-minijvm](https://github.com/zlgopen/awtk-minijvm): [AWTK](https://github.com/zlgopen/awtk) cross-platform native UI bound to miniJVM.
- [LWJGUI-Mobile](https://github.com/orange451/LWJGUI-Mobile): Java LWJGL UI library.
- [BiBiX](https://github.com/digitalgust/BiBiX): Java instant messenger.
- [miniJVM web demo](https://java-on-web.org/examples/): miniJVM web demo.

<span id="linkref"/>

## Referenced Projects and Technologies

- [Oracle CLDC](http://www.oracle.com/technetwork/java/cldc-141990.html): CLDC API reference.
- [OpenJDK](https://openjdk.java.net/): Java API reference.
- [Miniz](https://github.com/richgel999/miniz): Reads JAR files.
- [Glfm](https://github.com/brackeen/glfm): Cross-platform (Android/iOS) GUI.
- [Nanovg](https://github.com/memononen/nanovg): GUI rendering.
- [Stb](https://github.com/nothings/stb): GUI TrueType fonts and images.
- [Glad](https://github.com/Dav1dde/glad): OpenGL/GLES header replacement.
- [Glfw](https://github.com/glfw/glfw): Cross-platform desktop GUI.
- [Dirent](https://github.com/tronkko/dirent): Linux-style file and directory APIs on Windows VC.
- [Tinycthread](https://github.com/tinycthread/tinycthread): Cross-platform threads.
- [JRegex](https://github.com/digitalgust/minijvm_third_lib/tree/master/jregex): Java string regex matching.
- [janino-continue](https://github.com/digitalgust/janino-continue): Self-hosting Java compiler with full Java 8 language support, including compilation on miniJVM using its available class library APIs.
- [MiniAudio](https://github.com/dr-soft/miniaudio): Java audio playback and capture.
- [Sljit](https://github.com/zherczeg/sljit): Platform-independent low-level JIT compiler.
- [Mbedtls](https://github.com/ARMmbed/mbedtls): HTTPS support via mbedtls.
- [Avian](https://github.com/ReadyTalk/avian): Java API reference.

## Recommended Development IDEs

- C / ObjC: JetBrains CLion, Xcode, Visual Studio
- Swift: Xcode
- Java: JetBrains IntelliJ IDEA, NetBeans
- Android: Android Studio

<span id="linkembed"/>

## Using miniJVM in a Project

Copy C sources from **/minijvm/c** into your project, and copy the built `minijvm_rt.jar` into your project's resource folder.

```
#include "jvm/jvm.h"

int main(int argc, char **argv) {
    char *bootclasspath = "../../binary/lib/minijvm_rt.jar";
    char *classpath = "../../binary/libex/minijvm_test.jar;./";
    char *main_name = "test.Foo3";

    s32 ret = 1;
    MiniJVM *jvm = jvm_create();
    if (jvm != NULL) {
        jvm->jdwp_enable = 0; // set to 1 to enable Java remote debugging
        jvm->jdwp_suspend_on_start = 0;
        jvm->max_heap_size = 25 * 1024 * 1024;

        ret = jvm_init(jvm, bootclasspath, classpath);
        if (ret) {
            printf("[ERROR] minijvm init error.\n");
        } else {
            ret = call_main(jvm, main_name, NULL);
        }
        jvm_destroy(jvm);
    }
    return ret;
}
```

## Third-Party Libraries

### janino-continue Java Compiler

- Project: [janino-continue](https://github.com/digitalgust/janino-continue), a continuation of Janino with full Java 8 source compilation support.
- Supports Java 8 language features, including generics and type inference, lambdas, method references, and default/static interface methods.
- Fully self-hosting: the compiler can compile its own complete source code, including on miniJVM, without relying on the JDK's `javac` compiler. The Janino backend requires `janino.jar` and `commons-compiler.jar`.
- Compiles Java expressions, blocks, class bodies, individual source files, and complete source sets. It also supports in-memory compilation and loading/executing the generated bytecode in the same JVM.

Java 8 language support and JDK library availability are separate. miniJVM provides a minimal bootstrap class library rather than the complete JDK 8 API. Sources that reference omitted JDK classes need the corresponding APIs on the compilation classpath and compatible implementations at runtime.

Build the latest compiler from the [janino-continue repository](https://github.com/digitalgust/janino-continue), or download the packaged JARs:

- [janino.jar](https://github.com/digitalgust/digitalgust.github.io/blob/main/lib/janino.jar?raw=true)
- [commons-compiler.jar](https://github.com/digitalgust/digitalgust.github.io/blob/main/lib/commons-compiler.jar?raw=true)

The standalone compiler entry point is `org.codehaus.commons.compiler.tools.Javac`. Run this example from a platform directory such as `binary/linux`; use `;` instead of `:` in the classpath on Windows:

```shell
# Compile binary/res/BpDeepTest.java with Java 8 source and target versions.
mini_jvm -bootclasspath ../lib/minijvm_rt.jar -cp "../libex/janino.jar:../libex/commons-compiler.jar" org.codehaus.commons.compiler.tools.Javac -bootclasspath ../lib/minijvm_rt.jar -source 8 -target 8 -encoding UTF-8 -d ../res/classes ../res/BpDeepTest.java
```

### LuaJ

- Project: [LuaJ](https://github.com/luaj/luaj)
- miniJVM adaptation: [Luaj minijvm](https://github.com/digitalgust/minijvm_third_lib)
- LuaJ is a lightweight, fast, Java-centric Lua interpreter for JME and JSE. It includes string, table, package, math, io, os, debug, coroutine, and luajava libraries, plus JSR-223 bindings, full metatag support, weak tables, and direct Lua-to-Java bytecode compilation.
- Download JAR:
- [luaj.jar](https://github.com/digitalgust/digitalgust.github.io/blob/main/lib/luaj.jar?raw=true)

```
mini_jvm -bootclasspath ../lib/minijvm_rt.jar -cp ../libex/luaj.jar Sample
```

## Screenshots

<table>
<tr>
<td>Windows mini_jvm GUI
  <div align=center><img width="210" height="160" src="https://raw.githubusercontent.com/digitalgust/miniJVM/master/doc/img/win.png"/></div>

</td>
<td>macOS mini_jvm GUI
  <div align=center><img width="210" height="160" src="https://raw.githubusercontent.com/digitalgust/miniJVM/master/doc/img/mac.png"/></div>

</td>
<td>Linux mini_jvm GUI
  <div align=center><img width="210" height="160" src="https://raw.githubusercontent.com/digitalgust/miniJVM/master/doc/img/centos.png"/></div>

</td>
<td>Web mini_jvm GUI
  <div align=center><img width="210" height="160" src="https://raw.githubusercontent.com/digitalgust/miniJVM/master/doc/img/web-glfw.png"/></div>
</td>
</tr>
</table>

<span id="linkdir"/>

## Directory Structure

```
.
├── binary              miniJVM binaries for builds (win32/win64/mac/linux)
├── desktop
│   ├── awtk_gui        open-source AWTK GUI JNI bindings
│   └── glfw_gui        desktop OpenGL, GLFW, miniaudio, native module
├── j2c                 tools to translate miniJVM Java source to C
│   ├── app
│   └── translator
├── minijvm             core source
│   ├── c               miniJVM C source
│   └── java            miniJVM runtime library
├── mobile
│   ├── androidapp      Android launcher
│   ├── assets          app resources (fonts, JARs, images, audio, etc.)
│   ├── c               mobile native libs: OpenGLES, GLFM framework, GUI JNI, glfmapp
│   ├── iosapp          iOS launcher
│   └── java            mobile Java libs, GUI, AppManager, example app
├── doc
└── test                miniJVM test cases
```

[< Back](#linkhome)

<a href="https://github.com/digitalgust/miniJVM/stargazers">
        <img width="500" alt="Star History Chart" src="https://api.star-history.com/svg?repos=digitalgust/miniJVM&type=Date">
</a>

<span id="linklicense"/>

## License

miniJVM-authored code is MIT licensed. The Java runtime also contains
OpenJDK-derived files under `GPL-2.0-only WITH Classpath-exception-2.0`.
The Classpath Exception permits linking independent applications without
placing those applications under the GPL. See [LICENSE](LICENSE) for the
license scope and distribution requirements.

Gust, digitalgust@163.com
