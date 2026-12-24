/* SPDX-License-Identifier: MIT */

/*
 * To change this license header, choose License Headers in Project Properties.
 * To change this template file, choose Tools | Templates
 * and open the template in the editor.
 */
package org.mini.reflect;

import org.mini.vm.RConst;
import org.mini.vm.RefNative;

import java.lang.reflect.Array;

/**
 * @author Gust
 */
public class DirectMemObj {

    /**
     * on DirectMemObj finalize call
     */
    public interface DMOFinalizer {

        void onFinalize();
    }

    //dont change field name
    long memAddr;
    int length;
    char typeDesc; //'1','2','4','8','R'

    //
    public final byte typeTag;  //RConst.TAG...
    DMOFinalizer finalizer;

    //

    /**
     * @param mem_addr
     * @param len
     */
    public DirectMemObj(long mem_addr, int len) {
        this(mem_addr, len, RConst.TAG_BYTE);
    }

    /**
     * It's a direct memory access obj , danger for write operation , danger for
     * read data safe
     * <p>
     * this class main aim to process native lib memory pointer.
     * <p>
     * like an array or ByteBuffer
     * <p>
     * typeTag is RConst.xxxtag
     *
     * @param mem_addr
     * @param len
     * @param type
     */
    public DirectMemObj(long mem_addr, int len, byte type) {
        if (len < 0) throw new IllegalArgumentException();
        this.memAddr = mem_addr;
        this.typeTag = type;
        this.length = len;
        typeDesc = RConst.getBytes(type);
    }

    public void setFinalizer(DMOFinalizer finalizer) {
        this.finalizer = finalizer;
    }

    /**
     *
     */
    @Override
    public void finalize() {
        try {
            super.finalize();
        } catch (Throwable ex) {
        }
        if (finalizer != null) {
            finalizer.onFinalize();
            //System.out.println("DMO finalized");
        }
    }

    public static <T> DirectMemObj allocate(int capacity) {
        Object arr = Array.newInstance(byte.class, capacity);
        return wrap(arr);
    }

    /**
     * direct allocate memory from heap
     *
     * @param capacity in byte
     * @return
     */
    public static <T> DirectMemObj allocate(int capacity, Class clazz) {
        Object arr = Array.newInstance(clazz, capacity);
        return wrap(arr);
    }

    // Keep a real GC edge. A raw address is exported only on an explicit getDataPtr().
    private Object arrayHolder;
    private int arrayOffset;

    public static <T> DirectMemObj wrap(T array) {
        return wrap(array, 0, Array.getLength(array));
    }

    public static <T> DirectMemObj wrap(T array, int offset, int length) {
        checkRange(offset, length, Array.getLength(array));
        DirectMemObj dmo = new DirectMemObj(0, length, arrayTag(array));
        dmo.arrayHolder = array;
        dmo.arrayOffset = offset;
        return dmo;
    }

    private static byte arrayTag(Object array) {
        if (array instanceof byte[]) return RConst.TAG_BYTE;
        if (array instanceof short[]) return RConst.TAG_SHORT;
        if (array instanceof char[]) return RConst.TAG_CHAR;
        if (array instanceof int[]) return RConst.TAG_INT;
        if (array instanceof long[]) return RConst.TAG_LONG;
        if (array instanceof float[]) return RConst.TAG_FLOAT;
        if (array instanceof double[]) return RConst.TAG_DOUBLE;
        if (array instanceof boolean[]) return RConst.TAG_BOOLEAN;
        if (array instanceof Object[]) return RConst.TAG_OBJECT;
        throw new IllegalArgumentException();
    }

    private static void checkRange(int start, int count, int size) {
        if (start < 0 || count < 0 || start > size - count) throw new IndexOutOfBoundsException();
    }

    private void checkAccess(int index, int count) {
        checkRange(index, count, length);
        if (arrayHolder == null && memAddr == 0 && count != 0) throw new NullPointerException();
    }

    /** Keep this wrapper alive while using the returned pointer. Off-heap references are not GC roots. */
    public long getDataPtr() {
        if (arrayHolder == null) return memAddr;
        int width = typeDesc == 'R' ? RefNative.refIdSize() : typeDesc - '0';
        return ReflectArray.getBodyPtr(arrayHolder) + (long) arrayOffset * width;
    }

    public int getLength() {
        return length;
    }

    public byte getTypeTag() {
        return typeTag;
    }

    public char getDesc() {
        return typeDesc;
    }

    public void setValObj(int index, Object val) {
        checkAccess(index, 1);
        if (arrayHolder != null) {
            Array.set(arrayHolder, arrayOffset + index, val);
            return;
        }
        if (typeDesc == 'R') {
            RefNative.heap_put_ref(memAddr + (long) index * RefNative.refIdSize(), 0, val);
            return;
        }
        switch (typeTag) {
            case RConst.TAG_BOOLEAN: setVal(index, (Boolean) val ? 1 : 0); break;
            case RConst.TAG_BYTE: setByte(index, (Byte) val); break;
            case RConst.TAG_SHORT: setShort(index, (Short) val); break;
            case RConst.TAG_CHAR: setChar(index, (Character) val); break;
            case RConst.TAG_INT: setInt(index, (Integer) val); break;
            case RConst.TAG_FLOAT: setFloat(index, (Float) val); break;
            case RConst.TAG_LONG: setLong(index, (Long) val); break;
            case RConst.TAG_DOUBLE: setDouble(index, (Double) val); break;
            default: throw new IllegalArgumentException();
        }
    }

    public Object getValObj(int index) {
        checkAccess(index, 1);
        if (arrayHolder != null) return Array.get(arrayHolder, arrayOffset + index);
        if (typeDesc == 'R') return getObject(index);
        switch (typeTag) {
            case RConst.TAG_BOOLEAN: return getVal(index) != 0;
            case RConst.TAG_BYTE: return getByte(index);
            case RConst.TAG_SHORT: return getShort(index);
            case RConst.TAG_CHAR: return getChar(index);
            case RConst.TAG_INT: return getInt(index);
            case RConst.TAG_FLOAT: return getFloat(index);
            case RConst.TAG_LONG: return getLong(index);
            case RConst.TAG_DOUBLE: return getDouble(index);
            default: throw new IllegalArgumentException();
        }
    }

    public Object getObject(int index) {
        checkAccess(index, 1);
        if (typeDesc != 'R') throw new IllegalArgumentException();
        if (arrayHolder != null) return ((Object[]) arrayHolder)[arrayOffset + index];
        return RefNative.heap_get_ref(memAddr + (long) index * RefNative.refIdSize(), 0);
    }

    // Preserve raw numeric reinterpretation but never convert a reference into a number.
    private long readBits(int index) {
        checkAccess(index, 1);
        if (typeDesc == 'R') throw new IllegalArgumentException();
        if (arrayHolder == null) return getVal(index);
        int i = arrayOffset + index;
        switch (typeTag) {
            case RConst.TAG_BOOLEAN: return ((boolean[]) arrayHolder)[i] ? 1 : 0;
            case RConst.TAG_BYTE: return ((byte[]) arrayHolder)[i];
            case RConst.TAG_SHORT: return ((short[]) arrayHolder)[i];
            case RConst.TAG_CHAR: return ((char[]) arrayHolder)[i];
            case RConst.TAG_INT: return ((int[]) arrayHolder)[i];
            case RConst.TAG_FLOAT: return Float.floatToRawIntBits(((float[]) arrayHolder)[i]);
            case RConst.TAG_LONG: return ((long[]) arrayHolder)[i];
            case RConst.TAG_DOUBLE: return Double.doubleToRawLongBits(((double[]) arrayHolder)[i]);
            default: throw new IllegalArgumentException();
        }
    }

    private void writeBits(int index, long bits) {
        checkAccess(index, 1);
        if (typeDesc == 'R') throw new IllegalArgumentException();
        if (arrayHolder == null) {
            setVal(index, bits);
            return;
        }
        int i = arrayOffset + index;
        switch (typeTag) {
            case RConst.TAG_BOOLEAN: ((boolean[]) arrayHolder)[i] = bits != 0; break;
            case RConst.TAG_BYTE: ((byte[]) arrayHolder)[i] = (byte) bits; break;
            case RConst.TAG_SHORT: ((short[]) arrayHolder)[i] = (short) bits; break;
            case RConst.TAG_CHAR: ((char[]) arrayHolder)[i] = (char) bits; break;
            case RConst.TAG_INT: ((int[]) arrayHolder)[i] = (int) bits; break;
            case RConst.TAG_FLOAT: ((float[]) arrayHolder)[i] = Float.intBitsToFloat((int) bits); break;
            case RConst.TAG_LONG: ((long[]) arrayHolder)[i] = bits; break;
            case RConst.TAG_DOUBLE: ((double[]) arrayHolder)[i] = Double.longBitsToDouble(bits); break;
            default: throw new IllegalArgumentException();
        }
    }

    public byte getByte(int index) {
        return (byte) readBits(index);
    }

    public short getShort(int index) {
        return (short) readBits(index);
    }

    public char getChar(int index) {
        return (char) readBits(index);
    }

    public int getInt(int index) {
        return (int) readBits(index);
    }

    public long getLong(int index) {
        return (long) readBits(index);
    }

    public float getFloat(int index) {
        return Float.intBitsToFloat((int) readBits(index));
    }

    public double getDouble(int index) {
        return Double.longBitsToDouble(readBits(index));
    }

    public void setByte(int index, byte val) {
        writeBits(index, val);
    }

    public void setShort(int index, short val) {
        writeBits(index, val);
    }

    public void setChar(int index, char val) {
        writeBits(index, val);
    }

    public void setInt(int index, int val) {
        writeBits(index, val);
    }

    public void setLong(int index, long val) {
        writeBits(index, val);
    }

    public void setFloat(int index, float val) {
        writeBits(index, Float.floatToRawIntBits(val));
    }

    public void setDouble(int index, double val) {
        writeBits(index, Double.doubleToRawLongBits(val));
    }

    public void copyTo(Object targetArray) {
        copyTo(0, targetArray, 0, length);
    }

    public void copyTo(int from, Object dst, int to, int count) {
        checkAccess(from, count);
        checkRange(to, count, Array.getLength(dst));
        if (arrayTag(dst) != (typeDesc == 'R' ? RConst.TAG_OBJECT : typeTag)) throw new IllegalArgumentException();
        if (arrayHolder != null) {
            System.arraycopy(arrayHolder, arrayOffset + from, dst, to, count);
        } else if (typeDesc == 'R') {
            for (int i = 0; i < count; i++) ((Object[]) dst)[to + i] = getObject(from + i);
        } else if (count != 0) {
            copyTo0(from, dst, to, count);
        }
    }

    public void copyFrom(Object srcArray) {
        copyFrom(0, srcArray, 0, length);
    }

    public void copyFrom(int from, Object src, int to, int count) {
        checkAccess(to, count);
        checkRange(from, count, Array.getLength(src));
        if (arrayTag(src) != (typeDesc == 'R' ? RConst.TAG_OBJECT : typeTag)) throw new IllegalArgumentException();
        if (arrayHolder != null) {
            System.arraycopy(src, from, arrayHolder, arrayOffset + to, count);
        } else if (typeDesc == 'R') {
            for (int i = 0; i < count; i++) setValObj(to + i, ((Object[]) src)[from + i]);
        } else if (count != 0) {
            copyFrom0(from, src, to, count);
        }
    }

    private native long getVal(int index);

    private native void setVal(int index, long val);

    private native void copyTo0(int src_offset, Object tgtArr, int tgt_offset, int len);

    private native void copyFrom0(int src_offset, Object srcArr, int tgt_offset, int len);


}
