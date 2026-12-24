/* Copyright (c) 2008-2015, Avian Contributors

   Permission to use, copy, modify, and/or distribute this software
   for any purpose with or without fee is hereby granted, provided
   that the above copyright notice and this permission notice appear
   in all copies.

   There is NO WARRANTY for this software.  See license.txt for
   details. */

package java.nio;

public abstract class CharBuffer extends Buffer implements Comparable<CharBuffer>, CharSequence {
    protected CharBuffer() {}

    protected CharBuffer(boolean readOnly, int cap) {
        readonly = readOnly;
        capacity = limit = cap;
    }

    public static CharBuffer allocate(int capacity) {
        if (capacity < 0) throw new IllegalArgumentException();
        return wrap(new char[capacity]);
    }

    public static CharBuffer wrap(char[] array) {
        return wrap(array, 0, array.length);
    }

    public static CharBuffer wrap(char[] array, int offset, int length) {
        checkBounds(offset, length, array.length);
        CharBuffer b = new CharBufferImpl(array, null, 0, array.length, false, false,
                ByteOrder.nativeOrder() == ByteOrder.BIG_ENDIAN);
        b.position = offset;
        b.limit = offset + length;
        return b;
    }

    public abstract CharBuffer asReadOnlyBuffer();
    public abstract CharBuffer slice();
    public abstract CharBuffer duplicate();
    public abstract CharBuffer compact();
    public abstract ByteOrder order();
    public abstract char[] array();
    public abstract CharBuffer put(CharBuffer src);
    public abstract CharBuffer put(char[] src, int offset, int length);
    public abstract CharBuffer get(char[] dst, int offset, int length);
    protected abstract void doPut(int index, char value);
    protected abstract char doGet(int index);

    public CharBuffer put(int index, char value) {
        checkWritable();
        checkIndex(index, 1);
        doPut(index, value);
        return this;
    }

    public CharBuffer put(char value) {
        checkWritable();
        if (!hasRemaining()) throw new BufferOverflowException();
        doPut(position++, value);
        return this;
    }

    public CharBuffer put(char[] src) {
        return put(src, 0, src.length);
    }

    public char get() {
        if (!hasRemaining()) throw new BufferUnderflowException();
        return doGet(position++);
    }

    public char get(int index) {
        checkIndex(index, 1);
        return doGet(index);
    }

    public CharBuffer get(char[] dst) {
        return get(dst, 0, dst.length);
    }

    public int length() {
        return remaining();
    }

    public char charAt(int index) {
        checkBounds(index, 1, remaining());
        return get(position + index);
    }

    public CharBuffer subSequence(int start, int end) {
        if (start < 0 || end < start || end > remaining()) throw new IndexOutOfBoundsException();
        CharBuffer b = duplicate();
        b.mark = -1;
        b.position = position + start;
        b.limit = position + end;
        return b;
    }

    public String toString() {
        char[] chars = new char[remaining()];
        duplicate().get(chars);
        return new String(chars);
    }

    private static int compare(char x, char y) {
        return x < y ? -1 : (x == y ? 0 : 1);
    }

    public int compareTo(CharBuffer other) {
        int n = Math.min(remaining(), other.remaining());
        for (int i = 0; i < n; i++) {
            int c = compare(get(position + i), other.get(other.position + i));
            if (c != 0) return c;
        }
        return remaining() - other.remaining();
    }

    public boolean equals(Object other) {
        return other == this || other instanceof CharBuffer && compareTo((CharBuffer) other) == 0;
    }

    public int hashCode() {
        int hash = 1;
        for (int i = limit - 1; i >= position; i--) hash = 31 * hash + (int) get(i);
        return hash;
    }
}
