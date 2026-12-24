/* Copyright (c) 2008-2015, Avian Contributors

   Permission to use, copy, modify, and/or distribute this software
   for any purpose with or without fee is hereby granted, provided
   that the above copyright notice and this permission notice appear
   in all copies.

   There is NO WARRANTY for this software.  See license.txt for
   details. */

package java.nio;

public abstract class FloatBuffer extends Buffer implements Comparable<FloatBuffer> {
    protected FloatBuffer() {}

    protected FloatBuffer(boolean readOnly, int cap) {
        readonly = readOnly;
        capacity = limit = cap;
    }

    public static FloatBuffer allocate(int capacity) {
        if (capacity < 0) throw new IllegalArgumentException();
        return wrap(new float[capacity]);
    }

    public static FloatBuffer wrap(float[] array) {
        return wrap(array, 0, array.length);
    }

    public static FloatBuffer wrap(float[] array, int offset, int length) {
        checkBounds(offset, length, array.length);
        FloatBuffer b = new FloatBufferImpl(array, null, 0, array.length, false, false,
                ByteOrder.nativeOrder() == ByteOrder.BIG_ENDIAN);
        b.position = offset;
        b.limit = offset + length;
        return b;
    }

    public abstract FloatBuffer asReadOnlyBuffer();
    public abstract FloatBuffer slice();
    public abstract FloatBuffer duplicate();
    public abstract FloatBuffer compact();
    public abstract ByteOrder order();
    public abstract float[] array();
    public abstract FloatBuffer put(FloatBuffer src);
    public abstract FloatBuffer put(float[] src, int offset, int length);
    public abstract FloatBuffer get(float[] dst, int offset, int length);
    protected abstract void doPut(int index, float value);
    protected abstract float doGet(int index);

    public FloatBuffer put(int index, float value) {
        checkWritable();
        checkIndex(index, 1);
        doPut(index, value);
        return this;
    }

    public FloatBuffer put(float value) {
        checkWritable();
        if (!hasRemaining()) throw new BufferOverflowException();
        doPut(position++, value);
        return this;
    }

    public FloatBuffer put(float[] src) {
        return put(src, 0, src.length);
    }

    public float get() {
        if (!hasRemaining()) throw new BufferUnderflowException();
        return doGet(position++);
    }

    public float get(int index) {
        checkIndex(index, 1);
        return doGet(index);
    }

    public FloatBuffer get(float[] dst) {
        return get(dst, 0, dst.length);
    }

    private static int compare(float x, float y) {
        if (x == y) return 0;
        if (x != x) return y != y ? 0 : 1;
        return y != y || x < y ? -1 : 1;
    }

    public int compareTo(FloatBuffer other) {
        int n = Math.min(remaining(), other.remaining());
        for (int i = 0; i < n; i++) {
            int c = compare(get(position + i), other.get(other.position + i));
            if (c != 0) return c;
        }
        return remaining() - other.remaining();
    }

    public boolean equals(Object other) {
        return other == this || other instanceof FloatBuffer && compareTo((FloatBuffer) other) == 0;
    }

    public int hashCode() {
        int hash = 1;
        for (int i = limit - 1; i >= position; i--) hash = 31 * hash + (int) get(i);
        return hash;
    }
}
