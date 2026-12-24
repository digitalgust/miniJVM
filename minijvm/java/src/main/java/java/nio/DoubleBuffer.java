/* Copyright (c) 2008-2015, Avian Contributors

   Permission to use, copy, modify, and/or distribute this software
   for any purpose with or without fee is hereby granted, provided
   that the above copyright notice and this permission notice appear
   in all copies.

   There is NO WARRANTY for this software.  See license.txt for
   details. */

package java.nio;

public abstract class DoubleBuffer extends Buffer implements Comparable<DoubleBuffer> {
    protected DoubleBuffer() {}

    protected DoubleBuffer(boolean readOnly, int cap) {
        readonly = readOnly;
        capacity = limit = cap;
    }

    public static DoubleBuffer allocate(int capacity) {
        if (capacity < 0) throw new IllegalArgumentException();
        return wrap(new double[capacity]);
    }

    public static DoubleBuffer wrap(double[] array) {
        return wrap(array, 0, array.length);
    }

    public static DoubleBuffer wrap(double[] array, int offset, int length) {
        checkBounds(offset, length, array.length);
        DoubleBuffer b = new DoubleBufferImpl(array, null, 0, array.length, false, false,
                ByteOrder.nativeOrder() == ByteOrder.BIG_ENDIAN);
        b.position = offset;
        b.limit = offset + length;
        return b;
    }

    public abstract DoubleBuffer asReadOnlyBuffer();
    public abstract DoubleBuffer slice();
    public abstract DoubleBuffer duplicate();
    public abstract DoubleBuffer compact();
    public abstract ByteOrder order();
    public abstract double[] array();
    public abstract DoubleBuffer put(DoubleBuffer src);
    public abstract DoubleBuffer put(double[] src, int offset, int length);
    public abstract DoubleBuffer get(double[] dst, int offset, int length);
    protected abstract void doPut(int index, double value);
    protected abstract double doGet(int index);

    public DoubleBuffer put(int index, double value) {
        checkWritable();
        checkIndex(index, 1);
        doPut(index, value);
        return this;
    }

    public DoubleBuffer put(double value) {
        checkWritable();
        if (!hasRemaining()) throw new BufferOverflowException();
        doPut(position++, value);
        return this;
    }

    public DoubleBuffer put(double[] src) {
        return put(src, 0, src.length);
    }

    public double get() {
        if (!hasRemaining()) throw new BufferUnderflowException();
        return doGet(position++);
    }

    public double get(int index) {
        checkIndex(index, 1);
        return doGet(index);
    }

    public DoubleBuffer get(double[] dst) {
        return get(dst, 0, dst.length);
    }

    private static int compare(double x, double y) {
        if (x == y) return 0;
        if (x != x) return y != y ? 0 : 1;
        return y != y || x < y ? -1 : 1;
    }

    public int compareTo(DoubleBuffer other) {
        int n = Math.min(remaining(), other.remaining());
        for (int i = 0; i < n; i++) {
            int c = compare(get(position + i), other.get(other.position + i));
            if (c != 0) return c;
        }
        return remaining() - other.remaining();
    }

    public boolean equals(Object other) {
        return other == this || other instanceof DoubleBuffer && compareTo((DoubleBuffer) other) == 0;
    }

    public int hashCode() {
        int hash = 1;
        for (int i = limit - 1; i >= position; i--) hash = 31 * hash + (int) get(i);
        return hash;
    }
}
