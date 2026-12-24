/* SPDX-License-Identifier: MIT */

/*
 * To change this license header, choose License Headers in Project Properties.
 * To change this template file, choose Tools | Templates
 * and open the template in the editor.
 */
package org.mini.reflect;

/** Native array allocation and legacy interoperability. Use java.lang.reflect.Array for element access. */
public class ReflectArray {

    public long arrayId;

    //

    /**
     *
     * @param array
     */
    public ReflectArray(long array) {
        arrayId = array;
    }


    public static native int getLength(Object arr);

    public static native byte getTypeTag(Object arr);

    /**
     * Exports a stable address for legacy native code. This pins the array for
     * its lifetime, but callers must still keep a strong reference to it.
     */
    public static native long getBodyPtr(Object array);

    /*
     * Private
     */
    public static native Object newArray(Class componentType, int length);

    public static native Object multiNewArray(Class componentType, int[] dimensions) throws IllegalArgumentException;
}
