/* Copyright (c) 2008-2015, Avian Contributors

   Permission to use, copy, modify, and/or distribute this software
   for any purpose with or without fee is hereby granted, provided
   that the above copyright notice and this permission notice appear
   in all copies.

   There is NO WARRANTY for this software.  See license.txt for
   details. */

package java.nio;

public abstract class ShortBuffer extends Buffer implements Comparable<ShortBuffer> {
    protected ShortBuffer() {}

    protected ShortBuffer(boolean readOnly, int cap) {
        readonly = readOnly;
        capacity = limit = cap;
    }

    public static ShortBuffer allocate(int capacity) {
        if (capacity < 0) throw new IllegalArgumentException();
        return wrap(new short[capacity]);
    }

    public static ShortBuffer wrap(short[] array) {
        return wrap(array, 0, array.length);
    }

    public static ShortBuffer wrap(short[] array, int offset, int length) {
        checkBounds(offset, length, array.length);
        ShortBuffer b = new ShortBufferImpl(array, null, 0, array.length, false, false,
                ByteOrder.nativeOrder() == ByteOrder.BIG_ENDIAN);
        b.position = offset;
        b.limit = offset + length;
        return b;
    }

    public abstract ShortBuffer asReadOnlyBuffer();
    public abstract ShortBuffer slice();
    public abstract ShortBuffer duplicate();
    public abstract ShortBuffer compact();
    public abstract ByteOrder order();
    public abstract short[] array();
    public abstract ShortBuffer put(ShortBuffer src);
    public abstract ShortBuffer put(short[] src, int offset, int length);
    public abstract ShortBuffer get(short[] dst, int offset, int length);
    protected abstract void doPut(int index, short value);
    protected abstract short doGet(int index);

    public ShortBuffer put(int index, short value) {
        checkWritable();
        checkIndex(index, 1);
        doPut(index, value);
        return this;
    }

    public ShortBuffer put(short value) {
        checkWritable();
        if (!hasRemaining()) throw new BufferOverflowException();
        doPut(position++, value);
        return this;
    }

    public ShortBuffer put(short[] src) {
        return put(src, 0, src.length);
    }

    public short get() {
        if (!hasRemaining()) throw new BufferUnderflowException();
        return doGet(position++);
    }

    public short get(int index) {
        checkIndex(index, 1);
        return doGet(index);
    }

    public ShortBuffer get(short[] dst) {
        return get(dst, 0, dst.length);
    }

    private static int compare(short x, short y) {
        return x < y ? -1 : (x == y ? 0 : 1);
    }

    public int compareTo(ShortBuffer other) {
        int n = Math.min(remaining(), other.remaining());
        for (int i = 0; i < n; i++) {
            int c = compare(get(position + i), other.get(other.position + i));
            if (c != 0) return c;
        }
        return remaining() - other.remaining();
    }

    public boolean equals(Object other) {
        return other == this || other instanceof ShortBuffer && compareTo((ShortBuffer) other) == 0;
    }

    public int hashCode() {
        int hash = 1;
        for (int i = limit - 1; i >= position; i--) hash = 31 * hash + (int) get(i);
        return hash;
    }
}
