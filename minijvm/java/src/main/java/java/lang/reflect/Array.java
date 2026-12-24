/*
 * Copyright (c) 2003, 2006, Oracle and/or its affiliates. All rights reserved.
 * DO NOT ALTER OR REMOVE COPYRIGHT NOTICES OR THIS FILE HEADER.
 *
 * This code is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License version 2 only, as
 * published by the Free Software Foundation.  Oracle designates this
 * particular file as subject to the "Classpath" exception as provided
 * by Oracle in the LICENSE file that accompanied this code.
 *
 * This code is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License
 * version 2 for more details (a copy is included in the LICENSE file that
 * accompanied this code).
 *
 * You should have received a copy of the GNU General Public License version
 * 2 along with this work; if not, write to the Free Software Foundation,
 * Inc., 51 Franklin St, Fifth Floor, Boston, MA 02110-1301 USA.
 *
 * Please contact Oracle, 500 Oracle Parkway, Redwood Shores, CA 94065 USA
 * or visit www.oracle.com if you need additional information or have any
 * questions.
 */


package java.lang.reflect;

import org.mini.reflect.ReflectArray;

/**
 * The <code>Array</code> class provides static methods to dynamically create
 * and access Java arrays.
 *
 * <p>
 * <code>Array</code> permits widening conversions to occur during a get or set
 * operation, but throws an <code>IllegalArgumentException</code> if a narrowing
 * conversion would occur.
 *
 * @author Nakul Saraiya
 */
public final class Array {

    /**
     * Constructor. Class Array is not instantiable.
     */
    private Array() {
    }

    /**
     * Creates a new array with the specified component typeTag and length.
     * Invoking this method is equivalent to creating an array as follows:
     * <blockquote>
     * <pre>
     * int[] x = {length};
     * Array.newInstance(componentType, x);
     * </pre>
     * </blockquote>
     *
     * @param componentType the <code>Class</code> object representing the
     *                      component typeTag of the new array
     * @param length        the length of the new array
     * @return the new array
     * @throws NullPointerException       if the specified
     *                                    <code>componentType</code> parameter is null
     * @throws IllegalArgumentException   if componentType is Void.TYPE
     * @throws NegativeArraySizeException if the specified
     *                                    <code>length</code> is negative
     */
    public static Object newInstance(Class<?> componentType, int length)
        throws NegativeArraySizeException {
        return ReflectArray.newArray(componentType, length);
    }

    /**
     * Creates a new array with the specified component typeTag and dimensions.
     * If <code>componentType</code> represents a non-array class or interface,
     * the new array has <code>dimensions.length</code> dimensions and&nbsp;
     * <code>componentType&nbsp;</code> as its component typeTag. If
     * <code>componentType</code> represents an array class, the number of
     * dimensions of the new array is equal to the sum of
     * <code>dimensions.length</code> and the number of dimensions of
     * <code>componentType</code>. In this case, the component typeTag of the
     * new array is the component typeTag of <code>componentType</code>.
     *
     * <p>
     * The number of dimensions of the new array must not exceed the number of
     * array dimensions supported by the implementation (typically 255).
     *
     * @param componentType the <code>Class</code> object representing the
     *                      component typeTag of the new array
     * @param dimensions    an array of <code>int</code> types representing the
     *                      dimensions of the new array
     * @return the new array
     * @throws NullPointerException       if the specified
     *                                    <code>componentType</code> argument is null
     * @throws IllegalArgumentException   if the specified
     *                                    <code>dimensions</code> argument is a zero-dimensional array, or if the
     *                                    number of requested dimensions exceeds the limit on the number of array
     *                                    dimensions supported by the implementation (typically 255), or if
     *                                    componentType is Void.TYPE.
     * @throws NegativeArraySizeException if any of the components in the
     *                                    specified <code>dimensions</code> argument is negative.
     */
    public static Object newInstance(Class<?> componentType, int... dimensions)
        throws IllegalArgumentException {
        return ReflectArray.multiNewArray(componentType, dimensions);
    }

    /**
     * Returns the length of the specified array object, as an <code>int</code>.
     *
     * @param array the array
     * @return the length of the array
     * @throws IllegalArgumentException if the object argument is not an
     *                                  array
     */
    public static int getLength(Object array)
        throws IllegalArgumentException {
        if (array instanceof Object[]) return ((Object[]) array).length;
        if (array instanceof boolean[]) return ((boolean[]) array).length;
        if (array instanceof byte[]) return ((byte[]) array).length;
        if (array instanceof short[]) return ((short[]) array).length;
        if (array instanceof char[]) return ((char[]) array).length;
        if (array instanceof int[]) return ((int[]) array).length;
        if (array instanceof long[]) return ((long[]) array).length;
        if (array instanceof float[]) return ((float[]) array).length;
        if (array instanceof double[]) return ((double[]) array).length;
        if (array == null) throw new NullPointerException();
        throw new IllegalArgumentException();
    }


    /**
     * Returns the value of the indexed component in the specified array object.
     * The value is automatically wrapped in an object if it has a primitive
     * typeTag.
     *
     * @param array the array
     * @param index the index
     * @return the (possibly wrapped) value of the indexed component in the
     * specified array
     * @throws NullPointerException           If the specified object is null
     * @throws IllegalArgumentException       If the specified object is not an
     *                                        array
     * @throws ArrayIndexOutOfBoundsException If the specified
     *                                        <code>index</code> argument is negative, or if it is greater than or
     *                                        equal to the length of the specified array
     */
    public static Object get(Object array, int index)
        throws IllegalArgumentException, ArrayIndexOutOfBoundsException {
        if (array instanceof Object[]) return ((Object[]) array)[index];
        if (array instanceof boolean[]) return ((boolean[]) array)[index];
        if (array instanceof byte[]) return ((byte[]) array)[index];
        if (array instanceof short[]) return ((short[]) array)[index];
        if (array instanceof char[]) return ((char[]) array)[index];
        if (array instanceof int[]) return ((int[]) array)[index];
        if (array instanceof long[]) return ((long[]) array)[index];
        if (array instanceof float[]) return ((float[]) array)[index];
        if (array instanceof double[]) return ((double[]) array)[index];
        if (array == null) throw new NullPointerException();
        throw new IllegalArgumentException();
    }

    /**
     * Returns the value of the indexed component in the specified array object,
     * as a <code>boolean</code>.
     *
     * @param array the array
     * @param index the index
     * @return the value of the indexed component in the specified array
     * @throws NullPointerException           If the specified object is null
     * @throws IllegalArgumentException       If the specified object is not an array,
     *                                        or if the indexed element cannot be converted to the return typeTag by an
     *                                        identity or widening conversion
     * @throws ArrayIndexOutOfBoundsException If the specified
     *                                        <code>index</code> argument is negative, or if it is greater than or
     *                                        equal to the length of the specified array
     * @see Array#get
     */
    public static boolean getBoolean(Object array, int index)
        throws IllegalArgumentException, ArrayIndexOutOfBoundsException {
        if (array instanceof boolean[]) return ((boolean[]) array)[index];
        checkIndex(array, index);
        throw new IllegalArgumentException();
    }

    /**
     * Returns the value of the indexed component in the specified array object,
     * as a <code>byte</code>.
     *
     * @param array the array
     * @param index the index
     * @return the value of the indexed component in the specified array
     * @throws NullPointerException           If the specified object is null
     * @throws IllegalArgumentException       If the specified object is not an array,
     *                                        or if the indexed element cannot be converted to the return typeTag by an
     *                                        identity or widening conversion
     * @throws ArrayIndexOutOfBoundsException If the specified
     *                                        <code>index</code> argument is negative, or if it is greater than or
     *                                        equal to the length of the specified array
     * @see Array#get
     */
    public static byte getByte(Object array, int index)
        throws IllegalArgumentException, ArrayIndexOutOfBoundsException {
        if (array instanceof byte[]) return ((byte[]) array)[index];
        checkIndex(array, index);
        throw new IllegalArgumentException();
    }

    /**
     * Returns the value of the indexed component in the specified array object,
     * as a <code>char</code>.
     *
     * @param array the array
     * @param index the index
     * @return the value of the indexed component in the specified array
     * @throws NullPointerException           If the specified object is null
     * @throws IllegalArgumentException       If the specified object is not an array,
     *                                        or if the indexed element cannot be converted to the return typeTag by an
     *                                        identity or widening conversion
     * @throws ArrayIndexOutOfBoundsException If the specified
     *                                        <code>index</code> argument is negative, or if it is greater than or
     *                                        equal to the length of the specified array
     * @see Array#get
     */
    public static char getChar(Object array, int index)
        throws IllegalArgumentException, ArrayIndexOutOfBoundsException {
        if (array instanceof char[]) return ((char[]) array)[index];
        checkIndex(array, index);
        throw new IllegalArgumentException();
    }

    /**
     * Returns the value of the indexed component in the specified array object,
     * as a <code>short</code>.
     *
     * @param array the array
     * @param index the index
     * @return the value of the indexed component in the specified array
     * @throws NullPointerException           If the specified object is null
     * @throws IllegalArgumentException       If the specified object is not an array,
     *                                        or if the indexed element cannot be converted to the return typeTag by an
     *                                        identity or widening conversion
     * @throws ArrayIndexOutOfBoundsException If the specified
     *                                        <code>index</code> argument is negative, or if it is greater than or
     *                                        equal to the length of the specified array
     * @see Array#get
     */
    public static short getShort(Object array, int index)
        throws IllegalArgumentException, ArrayIndexOutOfBoundsException {
        if (array instanceof byte[]) return ((byte[]) array)[index];
        if (array instanceof short[]) return ((short[]) array)[index];
        checkIndex(array, index);
        throw new IllegalArgumentException();
    }

    /**
     * Returns the value of the indexed component in the specified array object,
     * as an <code>int</code>.
     *
     * @param array the array
     * @param index the index
     * @return the value of the indexed component in the specified array
     * @throws NullPointerException           If the specified object is null
     * @throws IllegalArgumentException       If the specified object is not an array,
     *                                        or if the indexed element cannot be converted to the return typeTag by an
     *                                        identity or widening conversion
     * @throws ArrayIndexOutOfBoundsException If the specified
     *                                        <code>index</code> argument is negative, or if it is greater than or
     *                                        equal to the length of the specified array
     * @see Array#get
     */
    public static int getInt(Object array, int index)
        throws IllegalArgumentException, ArrayIndexOutOfBoundsException {
        if (array instanceof byte[]) return ((byte[]) array)[index];
        if (array instanceof short[]) return ((short[]) array)[index];
        if (array instanceof char[]) return ((char[]) array)[index];
        if (array instanceof int[]) return ((int[]) array)[index];
        checkIndex(array, index);
        throw new IllegalArgumentException();
    }

    /**
     * Returns the value of the indexed component in the specified array object,
     * as a <code>long</code>.
     *
     * @param array the array
     * @param index the index
     * @return the value of the indexed component in the specified array
     * @throws NullPointerException           If the specified object is null
     * @throws IllegalArgumentException       If the specified object is not an array,
     *                                        or if the indexed element cannot be converted to the return typeTag by an
     *                                        identity or widening conversion
     * @throws ArrayIndexOutOfBoundsException If the specified
     *                                        <code>index</code> argument is negative, or if it is greater than or
     *                                        equal to the length of the specified array
     * @see Array#get
     */
    public static long getLong(Object array, int index)
        throws IllegalArgumentException, ArrayIndexOutOfBoundsException {
        if (array instanceof byte[]) return ((byte[]) array)[index];
        if (array instanceof short[]) return ((short[]) array)[index];
        if (array instanceof char[]) return ((char[]) array)[index];
        if (array instanceof int[]) return ((int[]) array)[index];
        if (array instanceof long[]) return ((long[]) array)[index];
        checkIndex(array, index);
        throw new IllegalArgumentException();
    }

    /**
     * Returns the value of the indexed component in the specified array object,
     * as a <code>float</code>.
     *
     * @param array the array
     * @param index the index
     * @return the value of the indexed component in the specified array
     * @throws NullPointerException           If the specified object is null
     * @throws IllegalArgumentException       If the specified object is not an array,
     *                                        or if the indexed element cannot be converted to the return typeTag by an
     *                                        identity or widening conversion
     * @throws ArrayIndexOutOfBoundsException If the specified
     *                                        <code>index</code> argument is negative, or if it is greater than or
     *                                        equal to the length of the specified array
     * @see Array#get
     */
    public static float getFloat(Object array, int index)
        throws IllegalArgumentException, ArrayIndexOutOfBoundsException {
        if (array instanceof byte[]) return ((byte[]) array)[index];
        if (array instanceof short[]) return ((short[]) array)[index];
        if (array instanceof char[]) return ((char[]) array)[index];
        if (array instanceof int[]) return ((int[]) array)[index];
        if (array instanceof long[]) return ((long[]) array)[index];
        if (array instanceof float[]) return ((float[]) array)[index];
        checkIndex(array, index);
        throw new IllegalArgumentException();
    }

    /**
     * Returns the value of the indexed component in the specified array object,
     * as a <code>double</code>.
     *
     * @param array the array
     * @param index the index
     * @return the value of the indexed component in the specified array
     * @throws NullPointerException           If the specified object is null
     * @throws IllegalArgumentException       If the specified object is not an array,
     *                                        or if the indexed element cannot be converted to the return typeTag by an
     *                                        identity or widening conversion
     * @throws ArrayIndexOutOfBoundsException If the specified
     *                                        <code>index</code> argument is negative, or if it is greater than or
     *                                        equal to the length of the specified array
     * @see Array#get
     */
    public static double getDouble(Object array, int index)
        throws IllegalArgumentException, ArrayIndexOutOfBoundsException {
        if (array instanceof byte[]) return ((byte[]) array)[index];
        if (array instanceof short[]) return ((short[]) array)[index];
        if (array instanceof char[]) return ((char[]) array)[index];
        if (array instanceof int[]) return ((int[]) array)[index];
        if (array instanceof long[]) return ((long[]) array)[index];
        if (array instanceof float[]) return ((float[]) array)[index];
        if (array instanceof double[]) return ((double[]) array)[index];
        checkIndex(array, index);
        throw new IllegalArgumentException();
    }

    /**
     * Sets the value of the indexed component of the specified array object to
     * the specified new value. The new value is first automatically unwrapped
     * if the array has a primitive component typeTag.
     *
     * @param array the array
     * @param index the index into the array
     * @param value the new value of the indexed component
     * @throws NullPointerException           If the specified object argument is null
     * @throws IllegalArgumentException       If the specified object argument is not
     *                                        an array, or if the array component typeTag is primitive and an
     *                                        unwrapping conversion fails
     * @throws ArrayIndexOutOfBoundsException If the specified
     *                                        <code>index</code> argument is negative, or if it is greater than or
     *                                        equal to the length of the specified array
     */
    public static void set(Object array, int index, Object value)
        throws IllegalArgumentException, ArrayIndexOutOfBoundsException {
        if (array instanceof Object[]) {
            try {
                ((Object[]) array)[index] = value;
            } catch (ArrayStoreException ex) {
                throw new IllegalArgumentException();
            }
            return;
        }
        if (value instanceof Boolean) { setBoolean(array, index, (Boolean) value); return; }
        if (value instanceof Byte) { setByte(array, index, (Byte) value); return; }
        if (value instanceof Short) { setShort(array, index, (Short) value); return; }
        if (value instanceof Character) { setChar(array, index, (Character) value); return; }
        if (value instanceof Integer) { setInt(array, index, (Integer) value); return; }
        if (value instanceof Long) { setLong(array, index, (Long) value); return; }
        if (value instanceof Float) { setFloat(array, index, (Float) value); return; }
        if (value instanceof Double) { setDouble(array, index, (Double) value); return; }
        checkIndex(array, index);
        throw new IllegalArgumentException();
    }

    /**
     * Sets the value of the indexed component of the specified array object to
     * the specified <code>boolean</code> value.
     *
     * @param array the array
     * @param index the index into the array
     * @param z     the new value of the indexed component
     * @throws NullPointerException           If the specified object argument is null
     * @throws IllegalArgumentException       If the specified object argument is not
     *                                        an array, or if the specified value cannot be converted to the underlying
     *                                        array's component typeTag by an identity or a primitive widening
     *                                        conversion
     * @throws ArrayIndexOutOfBoundsException If the specified
     *                                        <code>index</code> argument is negative, or if it is greater than or
     *                                        equal to the length of the specified array
     * @see Array#set
     */
    public static void setBoolean(Object array, int index, boolean z)
        throws IllegalArgumentException, ArrayIndexOutOfBoundsException {
        if (array instanceof boolean[]) { ((boolean[]) array)[index] = z; return; }
        checkIndex(array, index);
        throw new IllegalArgumentException();
    }

    /**
     * Sets the value of the indexed component of the specified array object to
     * the specified <code>byte</code> value.
     *
     * @param array the array
     * @param index the index into the array
     * @param b     the new value of the indexed component
     * @throws NullPointerException           If the specified object argument is null
     * @throws IllegalArgumentException       If the specified object argument is not
     *                                        an array, or if the specified value cannot be converted to the underlying
     *                                        array's component typeTag by an identity or a primitive widening
     *                                        conversion
     * @throws ArrayIndexOutOfBoundsException If the specified
     *                                        <code>index</code> argument is negative, or if it is greater than or
     *                                        equal to the length of the specified array
     * @see Array#set
     */
    public static void setByte(Object array, int index, byte b)
        throws IllegalArgumentException, ArrayIndexOutOfBoundsException {
        if (array instanceof byte[]) { ((byte[]) array)[index] = b; return; }
        if (array instanceof short[]) { ((short[]) array)[index] = b; return; }
        if (array instanceof int[]) { ((int[]) array)[index] = b; return; }
        if (array instanceof long[]) { ((long[]) array)[index] = b; return; }
        if (array instanceof float[]) { ((float[]) array)[index] = b; return; }
        if (array instanceof double[]) { ((double[]) array)[index] = b; return; }
        checkIndex(array, index);
        throw new IllegalArgumentException();
    }

    /**
     * Sets the value of the indexed component of the specified array object to
     * the specified <code>char</code> value.
     *
     * @param array the array
     * @param index the index into the array
     * @param c     the new value of the indexed component
     * @throws NullPointerException           If the specified object argument is null
     * @throws IllegalArgumentException       If the specified object argument is not
     *                                        an array, or if the specified value cannot be converted to the underlying
     *                                        array's component typeTag by an identity or a primitive widening
     *                                        conversion
     * @throws ArrayIndexOutOfBoundsException If the specified
     *                                        <code>index</code> argument is negative, or if it is greater than or
     *                                        equal to the length of the specified array
     * @see Array#set
     */
    public static void setChar(Object array, int index, char c)
        throws IllegalArgumentException, ArrayIndexOutOfBoundsException {
        if (array instanceof char[]) { ((char[]) array)[index] = c; return; }
        if (array instanceof int[]) { ((int[]) array)[index] = c; return; }
        if (array instanceof long[]) { ((long[]) array)[index] = c; return; }
        if (array instanceof float[]) { ((float[]) array)[index] = c; return; }
        if (array instanceof double[]) { ((double[]) array)[index] = c; return; }
        checkIndex(array, index);
        throw new IllegalArgumentException();
    }

    /**
     * Sets the value of the indexed component of the specified array object to
     * the specified <code>short</code> value.
     *
     * @param array the array
     * @param index the index into the array
     * @param s     the new value of the indexed component
     * @throws NullPointerException           If the specified object argument is null
     * @throws IllegalArgumentException       If the specified object argument is not
     *                                        an array, or if the specified value cannot be converted to the underlying
     *                                        array's component typeTag by an identity or a primitive widening
     *                                        conversion
     * @throws ArrayIndexOutOfBoundsException If the specified
     *                                        <code>index</code> argument is negative, or if it is greater than or
     *                                        equal to the length of the specified array
     * @see Array#set
     */
    public static void setShort(Object array, int index, short s)
        throws IllegalArgumentException, ArrayIndexOutOfBoundsException {
        if (array instanceof short[]) { ((short[]) array)[index] = s; return; }
        if (array instanceof int[]) { ((int[]) array)[index] = s; return; }
        if (array instanceof long[]) { ((long[]) array)[index] = s; return; }
        if (array instanceof float[]) { ((float[]) array)[index] = s; return; }
        if (array instanceof double[]) { ((double[]) array)[index] = s; return; }
        checkIndex(array, index);
        throw new IllegalArgumentException();
    }

    /**
     * Sets the value of the indexed component of the specified array object to
     * the specified <code>int</code> value.
     *
     * @param array the array
     * @param index the index into the array
     * @param i     the new value of the indexed component
     * @throws NullPointerException           If the specified object argument is null
     * @throws IllegalArgumentException       If the specified object argument is not
     *                                        an array, or if the specified value cannot be converted to the underlying
     *                                        array's component typeTag by an identity or a primitive widening
     *                                        conversion
     * @throws ArrayIndexOutOfBoundsException If the specified
     *                                        <code>index</code> argument is negative, or if it is greater than or
     *                                        equal to the length of the specified array
     * @see Array#set
     */
    public static void setInt(Object array, int index, int i)
        throws IllegalArgumentException, ArrayIndexOutOfBoundsException {
        if (array instanceof int[]) { ((int[]) array)[index] = i; return; }
        if (array instanceof long[]) { ((long[]) array)[index] = i; return; }
        if (array instanceof float[]) { ((float[]) array)[index] = i; return; }
        if (array instanceof double[]) { ((double[]) array)[index] = i; return; }
        checkIndex(array, index);
        throw new IllegalArgumentException();
    }

    /**
     * Sets the value of the indexed component of the specified array object to
     * the specified <code>long</code> value.
     *
     * @param array the array
     * @param index the index into the array
     * @param l     the new value of the indexed component
     * @throws NullPointerException           If the specified object argument is null
     * @throws IllegalArgumentException       If the specified object argument is not
     *                                        an array, or if the specified value cannot be converted to the underlying
     *                                        array's component typeTag by an identity or a primitive widening
     *                                        conversion
     * @throws ArrayIndexOutOfBoundsException If the specified
     *                                        <code>index</code> argument is negative, or if it is greater than or
     *                                        equal to the length of the specified array
     * @see Array#set
     */
    public static void setLong(Object array, int index, long l)
        throws IllegalArgumentException, ArrayIndexOutOfBoundsException {
        if (array instanceof long[]) { ((long[]) array)[index] = l; return; }
        if (array instanceof float[]) { ((float[]) array)[index] = l; return; }
        if (array instanceof double[]) { ((double[]) array)[index] = l; return; }
        checkIndex(array, index);
        throw new IllegalArgumentException();
    }

    /**
     * Sets the value of the indexed component of the specified array object to
     * the specified <code>float</code> value.
     *
     * @param array the array
     * @param index the index into the array
     * @param f     the new value of the indexed component
     * @throws NullPointerException           If the specified object argument is null
     * @throws IllegalArgumentException       If the specified object argument is not
     *                                        an array, or if the specified value cannot be converted to the underlying
     *                                        array's component typeTag by an identity or a primitive widening
     *                                        conversion
     * @throws ArrayIndexOutOfBoundsException If the specified
     *                                        <code>index</code> argument is negative, or if it is greater than or
     *                                        equal to the length of the specified array
     * @see Array#set
     */
    public static void setFloat(Object array, int index, float f)
        throws IllegalArgumentException, ArrayIndexOutOfBoundsException {
        if (array instanceof float[]) { ((float[]) array)[index] = f; return; }
        if (array instanceof double[]) { ((double[]) array)[index] = f; return; }
        checkIndex(array, index);
        throw new IllegalArgumentException();
    }

    /**
     * Sets the value of the indexed component of the specified array object to
     * the specified <code>double</code> value.
     *
     * @param array the array
     * @param index the index into the array
     * @param d     the new value of the indexed component
     * @throws NullPointerException           If the specified object argument is null
     * @throws IllegalArgumentException       If the specified object argument is not
     *                                        an array, or if the specified value cannot be converted to the underlying
     *                                        array's component typeTag by an identity or a primitive widening
     *                                        conversion
     * @throws ArrayIndexOutOfBoundsException If the specified
     *                                        <code>index</code> argument is negative, or if it is greater than or
     *                                        equal to the length of the specified array
     * @see Array#set
     */
    public static void setDouble(Object array, int index, double d)
        throws IllegalArgumentException, ArrayIndexOutOfBoundsException {
        if (array instanceof double[]) { ((double[]) array)[index] = d; return; }
        checkIndex(array, index);
        throw new IllegalArgumentException();
    }


    private static void checkIndex(Object array, int index) {
        int length = getLength(array);
        if (index < 0 || index >= length) throw new ArrayIndexOutOfBoundsException(index);
    }
}
