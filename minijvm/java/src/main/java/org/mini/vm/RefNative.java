/* SPDX-License-Identifier: MIT */

/*
 * To change this license header, choose License Headers in Project Properties.
 * To change this template file, choose Tools | Templates
 * and open the template in the editor.
 */
package org.mini.vm;

import java.net.URL;

/**
 * @author gust
 */
public class RefNative {


    public static native int refIdSize();

    /** Legacy address export. Pins the object but does not keep it alive. */
    public static native long obj2id(Object o);

    /** Only for a still-live object previously exported by obj2id, never for metadata IDs. */
    public static native Object id2obj(long objId);

    public static native Class[] getClasses();

    public static native Class getBootstrapClassByName(String className);//only get bootstrap class, other return null

    public static native int setLocalVal(long frame, int slot, byte type, long value, int bytes);

    public static native int getLocalVal(long frame, int slot, ValueType val);

    public static native Object newWithoutInit(Class cl);

    //thread method
    static public native Thread[] getThreads();

    static public native int getStatus(Thread t);

    static public native int suspendThread(Thread t);

    static public native int resumeThread(Thread t);

    static public native int getSuspendCount(Thread t);

    static public native int getFrameCount(Thread t);

    static public native int stopThread(Thread t, Object obj);

    /**
     * The Runnable this thread will execute (null when the subclass overrides
     * run()). Container code (e.g. AppLoader) uses it to attribute threads
     * to their owning application by the runnable's class loader. Exposed as
     * a native instead of a Thread method so code compiled against a stock
     * JDK Thread still links.
     */
    static public native Runnable getThreadTarget(Thread t);

    static public native long getStackFrame(Thread t);

    //
    public static native int getGarbageMarkCounter();

    public static native int getGarbageStatus();

    public static native int dumpHeap(String path, int flags);

    public static native Class defineClass(ClassLoader cloader, String name, byte[] bytecodes, int offset, int length);

    public static native void addJarToClasspath(String jarFullPath);

    public static native Class findLoadedClass0(ClassLoader loader, String name);

    public static native URL findResource0(ClassLoader loader, String path);

    //
    //
    public static native long heap_calloc(int capacity);

    public static native void heap_free(long memAddr);

    public static native void heap_put_byte(long memAddr, int byteIndex, byte value);

    public static native byte heap_get_byte(long memAddr, int byteIndex);

    public static native void heap_put_short(long memAddr, int byteIndex, short value);

    public static native short heap_get_short(long memAddr, int byteIndex);

    public static native void heap_put_int(long memAddr, int byteIndex, int value);

    public static native int heap_get_int(long memAddr, int byteIndex);

    public static native void heap_put_long(long memAddr, int byteIndex, long value);

    public static native long heap_get_long(long memAddr, int byteIndex);

    public static native void heap_put_float(long memAddr, int byteIndex, float value);

    public static native float heap_get_float(long memAddr, int byteIndex);

    public static native void heap_put_double(long memAddr, int byteIndex, double value);

    public static native double heap_get_double(long memAddr, int byteIndex);

    public static native void heap_put_ref(long memAddr, int byteIndex, Object value);

    public static native Object heap_get_ref(long memAddr, int byteIndex);

    public static native void heap_copy(long srcMemAddr, int srcPos, long destMemAddr, int destPos, int length);

    public static native int heap_bin_search(long srcMemAddr, int srcLen, long keyMemAddr, int keyLen);

    public static native void heap_fill(long srcMemAddr, int srcLen, long valMemAddr, int valLen);

    public static native int heap_endian();

    public static native Class<?> getCallerClass();

    public static native void initNativeClassLoader(ClassLoader cloader, ClassLoader parent);

    public static native void destroyNativeClassLoader(ClassLoader cloader);

    public static native void stringFromUtf8Bytes(String target, byte[] utf8Bytes, int offset, int length);

    public static native byte[] stringToUtf8Bytes(String source);

    public static native byte[] toCstyleBytes(String s);

    public static native void resetProfile();

    public static native String getProfileAll();

    public static native void watchSlowCallMethod(int methodId, long thresholdNs);

    public static native void unwatchSlowCallMethod(int methodId);

    public static native void clearSlowCallWatch();

    public static native void clearSlowCallCache();

    public static native String[] getSlowCallSnapshotList();

    public static native byte[] getSlowCallStackSnapshot(int index);

    public static native String getMethodByUniId(int methodId);

    public static native String getSlowCallWatchMethods();
}
