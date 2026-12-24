/* Copyright (c) 2008-2015, Avian Contributors

   Permission to use, copy, modify, and/or distribute this software
   for any purpose with or without fee is hereby granted, provided
   that the above copyright notice and this permission notice appear
   in all copies.

   There is NO WARRANTY for this software.  See license.txt for
   details. */

package java.nio;

public abstract class IntBuffer extends Buffer implements Comparable<IntBuffer> {
    protected IntBuffer() {}

    protected IntBuffer(boolean readOnly, int cap) {
        readonly = readOnly;
        capacity = limit = cap;
    }

    public static IntBuffer allocate(int capacity) {
        if (capacity < 0) throw new IllegalArgumentException();
        return wrap(new int[capacity]);
    }

    public static IntBuffer wrap(int[] array) {
        return wrap(array, 0, array.length);
    }

    public static IntBuffer wrap(int[] array, int offset, int length) {
        checkBounds(offset, length, array.length);
        IntBuffer b = new IntBufferImpl(array, null, 0, array.length, false, false,
                ByteOrder.nativeOrder() == ByteOrder.BIG_ENDIAN);
        b.position = offset;
        b.limit = offset + length;
        return b;
    }

    public abstract IntBuffer asReadOnlyBuffer();
    public abstract IntBuffer slice();
    public abstract IntBuffer duplicate();
    public abstract IntBuffer compact();
    public abstract ByteOrder order();
    public abstract int[] array();
    public abstract IntBuffer put(IntBuffer src);
    public abstract IntBuffer put(int[] src, int offset, int length);
    public abstract IntBuffer get(int[] dst, int offset, int length);
    protected abstract void doPut(int index, int value);
    protected abstract int doGet(int index);

    public IntBuffer put(int index, int value) {
        checkWritable();
        checkIndex(index, 1);
        doPut(index, value);
        return this;
    }

    public IntBuffer put(int value) {
        checkWritable();
        if (!hasRemaining()) throw new BufferOverflowException();
        doPut(position++, value);
        return this;
    }

    public IntBuffer put(int[] src) {
        return put(src, 0, src.length);
    }

    public int get() {
        if (!hasRemaining()) throw new BufferUnderflowException();
        return doGet(position++);
    }

    public int get(int index) {
        checkIndex(index, 1);
        return doGet(index);
    }

    public IntBuffer get(int[] dst) {
        return get(dst, 0, dst.length);
    }

    private static int compare(int x, int y) {
        return x < y ? -1 : (x == y ? 0 : 1);
    }

    public int compareTo(IntBuffer other) {
        int n = Math.min(remaining(), other.remaining());
        for (int i = 0; i < n; i++) {
            int c = compare(get(position + i), other.get(other.position + i));
            if (c != 0) return c;
        }
        return remaining() - other.remaining();
    }

    public boolean equals(Object other) {
        return other == this || other instanceof IntBuffer && compareTo((IntBuffer) other) == 0;
    }

    public int hashCode() {
        int hash = 1;
        for (int i = limit - 1; i >= position; i--) hash = 31 * hash + (int) get(i);
        return hash;
    }
}
