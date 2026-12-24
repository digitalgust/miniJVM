/* Copyright (c) 2008-2015, Avian Contributors

   Permission to use, copy, modify, and/or distribute this software
   for any purpose with or without fee is hereby granted, provided
   that the above copyright notice and this permission notice appear
   in all copies.

   There is NO WARRANTY for this software.  See license.txt for
   details. */

package sun.misc;

import org.mini.vm.RConst;
import org.mini.vm.RefNative;

import java.lang.reflect.Field;

public final class Unsafe {

    private static final Unsafe theUnsafe = new Unsafe();

    public static Unsafe getUnsafe() {
        return theUnsafe;
    }

    public long allocateMemory(long bytes) {
        if (bytes < 0 || bytes > Integer.MAX_VALUE) {
            throw new IllegalArgumentException("invalid size: " + bytes);
        }
        return RefNative.heap_calloc((int) bytes);
    }

    public void setMemory(Object base, long offset, long count, byte value) {
        if (count < 0 || count > Integer.MAX_VALUE || base instanceof Object[]) throw new IllegalArgumentException();
        if (count == 0) return;
        if (base instanceof byte[] && offset >= 0 && offset <= ((byte[]) base).length - count) {
            java.util.Arrays.fill((byte[]) base, (int) offset, (int) (offset + count), value);
        } else {
            fillBytes(base, offset, (int) count, value);
        }
    }

    public void freeMemory(long address) {
        RefNative.heap_free(address);
    }

    public byte getByte(long address) {
        return RefNative.heap_get_byte(address, 0);
    }

    public void putByte(long address, byte x) {
        RefNative.heap_put_byte(address, 0, x);
    }

    public short getShort(long address) {
        return RefNative.heap_get_short(address, 0);
    }

    public void putShort(long address, short x) {
        RefNative.heap_put_short(address, 0, x);
    }

    public char getChar(long address) {
        return (char) (RefNative.heap_get_short(address, 0) & 0xffff);
    }

    public void putChar(long address, char x) {
        RefNative.heap_put_short(address, 0, (short) x);
    }

    public int getInt(long address) {
        return RefNative.heap_get_int(address, 0);
    }

    public void putInt(long address, int x) {
        RefNative.heap_put_int(address, 0, x);
    }

    public long getLong(long address) {
        return RefNative.heap_get_long(address, 0);
    }

    public void putLong(long address, long x) {
        RefNative.heap_put_long(address, 0, x);
    }

    public float getFloat(long address) {
        return RefNative.heap_get_float(address, 0);
    }

    public void putFloat(long address, float x) {
        RefNative.heap_put_float(address, 0, x);
    }

    public double getDouble(long address) {
        return RefNative.heap_get_double(address, 0);
    }

    public void putDouble(long address, double x) {
        RefNative.heap_put_double(address, 0, x);
    }

    // Arbitrary field offsets, volatile accesses and unaligned transfers need VM support.
    // Keep the base as an Object until the actual load/store. A null base is an absolute address.
    private native long readBits(Object base, long offset, int width);
    private native void writeBits(Object base, long offset, int width, long bits);
    private native void fillBytes(Object base, long offset, int count, byte value);
    private native void copyBytes(Object src, long from, Object dst, long to, int count);

    public boolean getBooleanVolatile(Object o, long offset) {
        return readBits(o, offset, 1) != 0;
    }

    public void putBooleanVolatile(Object o, long offset, boolean x) {
        writeBits(o, offset, 1, x ? 1 : 0);
    }

    public byte getByteVolatile(Object o, long offset) {
        return (byte) readBits(o, offset, 1);
    }

    public void putByteVolatile(Object o, long offset, byte x) {
        writeBits(o, offset, 1, x);
    }

    public short getShortVolatile(Object o, long offset) {
        return (short) readBits(o, offset, 2);
    }

    public void putShortVolatile(Object o, long offset, short x) {
        writeBits(o, offset, 2, x);
    }

    public char getCharVolatile(Object o, long offset) {
        return (char) readBits(o, offset, 2);
    }

    public void putCharVolatile(Object o, long offset, char x) {
        writeBits(o, offset, 2, x);
    }

    public int getIntVolatile(Object o, long offset) {
        return (int) readBits(o, offset, 4);
    }

    public void putIntVolatile(Object o, long offset, int x) {
        writeBits(o, offset, 4, x);
    }

    public float getFloatVolatile(Object o, long offset) {
        return Float.intBitsToFloat((int) readBits(o, offset, 4));
    }

    public void putFloatVolatile(Object o, long offset, float x) {
        writeBits(o, offset, 4, Float.floatToRawIntBits(x));
    }

    public double getDoubleVolatile(Object o, long offset) {
        return Double.longBitsToDouble(readBits(o, offset, 8));
    }

    public void putDoubleVolatile(Object o, long offset, double x) {
        writeBits(o, offset, 8, Double.doubleToRawLongBits(x));
    }

    public long getLongVolatile(Object o, long offset) {
        return readBits(o, offset, 8);
    }

    public void putLongVolatile(Object o, long offset, long x) {
        writeBits(o, offset, 8, x);
    }

    public native Object getObjectVolatile(Object o, long offset);

    public native void putObjectVolatile(Object o, long offset, Object x);

    public int getInt(Object o, long offset) {
        if (o instanceof int[] && offset >= 0 && offset <= Integer.MAX_VALUE && (offset & 3) == 0) return ((int[]) o)[(int) offset / 4];
        return getIntVolatile(o, offset);
    }

    public void putInt(Object o, long offset, int x) {
        if (o instanceof int[] && offset >= 0 && offset <= Integer.MAX_VALUE && (offset & 3) == 0) ((int[]) o)[(int) offset / 4] = x;
        else putIntVolatile(o, offset, x);
    }

    public short getShort(Object o, long offset) {
        if (o instanceof short[] && offset >= 0 && offset <= Integer.MAX_VALUE && (offset & 1) == 0) return ((short[]) o)[(int) offset / 2];
        return getShortVolatile(o, offset);
    }

    public void putShort(Object o, long offset, short x) {
        if (o instanceof short[] && offset >= 0 && offset <= Integer.MAX_VALUE && (offset & 1) == 0) ((short[]) o)[(int) offset / 2] = x;
        else putShortVolatile(o, offset, x);
    }

    public byte getByte(Object o, long offset) {
        if (o instanceof byte[] && offset >= 0 && offset <= Integer.MAX_VALUE) return ((byte[]) o)[(int) offset];
        return getByteVolatile(o, offset);
    }

    public void putByte(Object o, long offset, byte x) {
        if (o instanceof byte[] && offset >= 0 && offset <= Integer.MAX_VALUE) ((byte[]) o)[(int) offset] = x;
        else putByteVolatile(o, offset, x);
    }

    public char getChar(Object o, long offset) {
        if (o instanceof char[] && offset >= 0 && offset <= Integer.MAX_VALUE && (offset & 1) == 0) return ((char[]) o)[(int) offset / 2];
        return getCharVolatile(o, offset);
    }

    public void putChar(Object o, long offset, char x) {
        if (o instanceof char[] && offset >= 0 && offset <= Integer.MAX_VALUE && (offset & 1) == 0) ((char[]) o)[(int) offset / 2] = x;
        else putCharVolatile(o, offset, x);
    }

    public long getLong(Object o, long offset) {
        if (o instanceof long[] && offset >= 0 && offset <= Integer.MAX_VALUE && (offset & 7) == 0) return ((long[]) o)[(int) offset / 8];
        return getLongVolatile(o, offset);
    }

    public void putLong(Object o, long offset, long x) {
        if (o instanceof long[] && offset >= 0 && offset <= Integer.MAX_VALUE && (offset & 7) == 0) ((long[]) o)[(int) offset / 8] = x;
        else putLongVolatile(o, offset, x);
    }

    public double getDouble(Object o, long offset) {
        if (o instanceof double[] && offset >= 0 && offset <= Integer.MAX_VALUE && (offset & 7) == 0) return ((double[]) o)[(int) offset / 8];
        return getDoubleVolatile(o, offset);
    }

    public void putDouble(Object o, long offset, double x) {
        if (o instanceof double[] && offset >= 0 && offset <= Integer.MAX_VALUE && (offset & 7) == 0) ((double[]) o)[(int) offset / 8] = x;
        else putDoubleVolatile(o, offset, x);
    }

    public float getFloat(Object o, long offset) {
        if (o instanceof float[] && offset >= 0 && offset <= Integer.MAX_VALUE && (offset & 3) == 0) return ((float[]) o)[(int) offset / 4];
        return getFloatVolatile(o, offset);
    }

    public void putFloat(Object o, long offset, float x) {
        if (o instanceof float[] && offset >= 0 && offset <= Integer.MAX_VALUE && (offset & 3) == 0) ((float[]) o)[(int) offset / 4] = x;
        else putFloatVolatile(o, offset, x);
    }

    public Object getObject(Object o, long offset) {
        return getObjectVolatile(o, offset);
    }

    public void putObject(Object o, long offset, Object x) {
        putObjectVolatile(o, offset, x);
    }

    public void putOrderedLong(Object o, long offset, long x) {
        putLongVolatile(o, offset, x);
    }

    public void putOrderedInt(Object o, long offset, int x) {
        putIntVolatile(o, offset, x);
    }

    public void putOrderedObject(Object o, long offset, Object x) {
        putObjectVolatile(o, offset, x);
    }

    public long objectFieldOffset(Field field) {
        long offset = objectFieldOffset(field.getRefField().fieldId);
        if (offset < 0) {
            throw new IllegalArgumentException("not an instance field: " + field);
        }
        return offset;
    }

    public Object staticFieldBase(Field field) {
        // statics live in a class-private area: staticFieldOffset returns the
        // absolute address of the slot, so a null base is the correct pairing.
        return null;
    }

    public long staticFieldOffset(Field field) {
        long address = staticFieldOffset(field.getRefField().fieldId);
        if (address < 0) {
            throw new IllegalArgumentException("not a static field: " + field);
        }
        return address;
    }

    public int arrayBaseOffset(Class<?> arrayClass) {
        return 0;
    }

    public int arrayIndexScale(Class<?> arrayClass) {
        // arrayClass.getName() for an array starts with '[', e.g. "[I", "[Ljava/lang/Object;".
        // RConst.getBytes returns the element width as a char ('1','2','4','8','R'); convert it
        // to a real byte count. Non-array classes fall through to the default (1).
        if (arrayClass != null && arrayClass.isArray()) {
            char c = RConst.getBytes((byte) arrayClass.getName().charAt(1));
            switch (c) {
                case '1':
                    return 1;
                case '2':
                    return 2;
                case '4':
                    return 4;
                case '8':
                    return 8;
                case 'R':
                    return RefNative.refIdSize();
                default:
                    break;
            }
        }
        return 1;
    }

    public void copyMemory(Object srcBase, long srcOffset,
                           Object destBase, long destOffset,
                           long count) {
        if (count < 0 || count > Integer.MAX_VALUE) {
            throw new IllegalArgumentException("invalid length: " + count);
        }
        if (count == 0) return;
        if (srcBase != null && destBase != null && srcBase.getClass() == destBase.getClass()
                && srcBase.getClass().isArray() && srcOffset >= 0 && srcOffset <= Integer.MAX_VALUE
                && destOffset >= 0 && destOffset <= Integer.MAX_VALUE) {
            int scale = arrayIndexScale(srcBase.getClass());
            if (((srcOffset | destOffset | count) & (scale - 1)) == 0) {
                System.arraycopy(srcBase, (int) srcOffset / scale, destBase, (int) destOffset / scale, (int) count / scale);
                return;
            }
        }
        // Partial reference slots or a raw copy to native memory would bypass the collector.
        if (srcBase instanceof Object[] || destBase instanceof Object[]) throw new IllegalArgumentException();
        copyBytes(srcBase, srcOffset, destBase, destOffset, (int) count);
    }

    public void copyMemory(long src, long dst, long count) {
        copyMemory(null, src, null, dst, count);
    }

    public void throwException(Throwable t) throws Throwable {
        throw t;
    }


    private native long objectFieldOffset(long native_field);

    private native long staticFieldOffset(long native_static_field);

    public int addressSize() {
        return RefNative.refIdSize();
    }

    public native long getAddress(long address);

    public native void putAddress(long address, long x);

    public native boolean compareAndSwapInt(Object o, long offset, int old, int new_);

    public native boolean compareAndSwapLong(Object o, long offset, long old, long new_);

    public native boolean compareAndSwapObject(Object o, long offset, Object old, Object new_);

    public native void park(boolean absolute, long time);

    public native void unpark(Object target);


}
