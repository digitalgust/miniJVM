/* Copyright (c) 2008-2015, Avian Contributors

   Permission to use, copy, modify, and/or distribute this software
   for any purpose with or without fee is hereby granted, provided
   that the above copyright notice and this permission notice appear
   in all copies.

   There is NO WARRANTY for this software.  See license.txt for
   details. */

package java.nio;

public abstract class ByteBuffer extends Buffer implements Comparable<ByteBuffer> {
    boolean big = true;

    protected ByteBuffer(boolean readOnly) {
        readonly = readOnly;
    }

    public static ByteBuffer allocate(int capacity) {
        return allocate(capacity, false);
    }

    // miniJVM uses GC-managed storage for direct buffers too. Do not expose its array.
    public static ByteBuffer allocateDirect(int capacity) {
        return allocate(capacity, true);
    }

    private static ByteBuffer allocate(int capacity, boolean direct) {
        if (capacity < 0) throw new IllegalArgumentException();
        return new ByteBufferImpl(new byte[capacity], 0, capacity, false, direct);
    }

    public static ByteBuffer wrap(byte[] array) {
        return wrap(array, 0, array.length);
    }

    public static ByteBuffer wrap(byte[] array, int offset, int length) {
        checkBounds(offset, length, array.length);
        ByteBuffer b = new ByteBufferImpl(array, 0, array.length, false, false);
        b.position = offset;
        b.limit = offset + length;
        return b;
    }

    public ByteBuffer order(ByteOrder order) {
        big = order == ByteOrder.BIG_ENDIAN;
        return this;
    }

    public ByteOrder order() {
        return big ? ByteOrder.BIG_ENDIAN : ByteOrder.LITTLE_ENDIAN;
    }

    public ByteBuffer put(byte[] src) {
        return put(src, 0, src.length);
    }

    public ByteBuffer get(byte[] dst) {
        return get(dst, 0, dst.length);
    }

    public abstract byte[] array();
    public abstract ByteBuffer put(ByteBuffer src);
    public abstract CharBuffer asCharBuffer();
    public abstract DoubleBuffer asDoubleBuffer();
    public abstract FloatBuffer asFloatBuffer();
    public abstract IntBuffer asIntBuffer();
    public abstract LongBuffer asLongBuffer();
    public abstract ByteBuffer asReadOnlyBuffer();
    public abstract ShortBuffer asShortBuffer();
    public abstract ByteBuffer compact();
    public abstract ByteBuffer slice();
    public abstract ByteBuffer duplicate();
    public abstract ByteBuffer put(byte[] arr, int offset, int len);
    public abstract ByteBuffer get(byte[] dst, int offset, int length);
    public abstract byte get(int index);
    public abstract byte get();
    public abstract char getChar();
    public abstract char getChar(int index);
    public abstract double getDouble();
    public abstract double getDouble(int index);
    public abstract float getFloat();
    public abstract float getFloat(int index);
    public abstract int getInt();
    public abstract int getInt(int index);
    public abstract long getLong();
    public abstract long getLong(int index);
    public abstract short getShort();
    public abstract short getShort(int index);
    public abstract ByteBuffer put(byte b);
    public abstract ByteBuffer put(int index, byte b);
    public abstract ByteBuffer putChar(char value);
    public abstract ByteBuffer putChar(int index, char value);
    public abstract ByteBuffer putDouble(double value);
    public abstract ByteBuffer putDouble(int index, double value);
    public abstract ByteBuffer putFloat(float value);
    public abstract ByteBuffer putFloat(int index, float value);
    public abstract ByteBuffer putInt(int value);
    public abstract ByteBuffer putInt(int index, int value);
    public abstract ByteBuffer putLong(int index, long value);
    public abstract ByteBuffer putLong(long value);
    public abstract ByteBuffer putShort(int index, short value);
    public abstract ByteBuffer putShort(short value);

    private static int compare(byte x, byte y) {
        return x < y ? -1 : (x == y ? 0 : 1);
    }

    public int compareTo(ByteBuffer other) {
        int n = Math.min(remaining(), other.remaining());
        for (int i = 0; i < n; i++) {
            int c = compare(get(position + i), other.get(other.position + i));
            if (c != 0) return c;
        }
        return remaining() - other.remaining();
    }

    public boolean equals(Object other) {
        return other == this || other instanceof ByteBuffer && compareTo((ByteBuffer) other) == 0;
    }

    public int hashCode() {
        int hash = 1;
        for (int i = limit - 1; i >= position; i--) hash = 31 * hash + (int) get(i);
        return hash;
    }
}
