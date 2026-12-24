/* Copyright (c) 2008-2015, Avian Contributors

   Permission to use, copy, modify, and/or distribute this software
   for any purpose with or without fee is hereby granted, provided
   that the above copyright notice and this permission notice appear
   in all copies.

   There is NO WARRANTY for this software.  See license.txt for
   details. */

package java.nio;

public abstract class LongBuffer extends Buffer implements Comparable<LongBuffer> {
    protected LongBuffer() {}

    protected LongBuffer(boolean readOnly, int cap) {
        readonly = readOnly;
        capacity = limit = cap;
    }

    public static LongBuffer allocate(int capacity) {
        if (capacity < 0) throw new IllegalArgumentException();
        return wrap(new long[capacity]);
    }

    public static LongBuffer wrap(long[] array) {
        return wrap(array, 0, array.length);
    }

    public static LongBuffer wrap(long[] array, int offset, int length) {
        checkBounds(offset, length, array.length);
        LongBuffer b = new LongBufferImpl(array, null, 0, array.length, false, false,
                ByteOrder.nativeOrder() == ByteOrder.BIG_ENDIAN);
        b.position = offset;
        b.limit = offset + length;
        return b;
    }

    public abstract LongBuffer asReadOnlyBuffer();
    public abstract LongBuffer slice();
    public abstract LongBuffer duplicate();
    public abstract LongBuffer compact();
    public abstract ByteOrder order();
    public abstract long[] array();
    public abstract LongBuffer put(LongBuffer src);
    public abstract LongBuffer put(long[] src, int offset, int length);
    public abstract LongBuffer get(long[] dst, int offset, int length);
    protected abstract void doPut(int index, long value);
    protected abstract long doGet(int index);

    public LongBuffer put(int index, long value) {
        checkWritable();
        checkIndex(index, 1);
        doPut(index, value);
        return this;
    }

    public LongBuffer put(long value) {
        checkWritable();
        if (!hasRemaining()) throw new BufferOverflowException();
        doPut(position++, value);
        return this;
    }

    public LongBuffer put(long[] src) {
        return put(src, 0, src.length);
    }

    public long get() {
        if (!hasRemaining()) throw new BufferUnderflowException();
        return doGet(position++);
    }

    public long get(int index) {
        checkIndex(index, 1);
        return doGet(index);
    }

    public LongBuffer get(long[] dst) {
        return get(dst, 0, dst.length);
    }

    private static int compare(long x, long y) {
        return x < y ? -1 : (x == y ? 0 : 1);
    }

    public int compareTo(LongBuffer other) {
        int n = Math.min(remaining(), other.remaining());
        for (int i = 0; i < n; i++) {
            int c = compare(get(position + i), other.get(other.position + i));
            if (c != 0) return c;
        }
        return remaining() - other.remaining();
    }

    public boolean equals(Object other) {
        return other == this || other instanceof LongBuffer && compareTo((LongBuffer) other) == 0;
    }

    public int hashCode() {
        int hash = 1;
        for (int i = limit - 1; i >= position; i--) hash = 31 * hash + (int) get(i);
        return hash;
    }
}
