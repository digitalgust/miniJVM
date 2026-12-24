/* Copyright (c) 2008-2015, Avian Contributors

   Permission to use, copy, modify, and/or distribute this software
   for any purpose with or without fee is hereby granted, provided
   that the above copyright notice and this permission notice appear
   in all copies.

   There is NO WARRANTY for this software.  See license.txt for
   details. */

package java.nio;

public abstract class Buffer {
    protected int capacity;
    protected int position;
    protected int limit;
    protected boolean readonly;

    int mark = -1;
    boolean direct;
    // Offset of element zero, in units of the backing array (bytes for byte views).
    int base;

    static void checkBounds(int start, int length, int size) {
        if (start < 0 || length < 0 || start > size - length)
            throw new IndexOutOfBoundsException();
    }

    final void checkWritable() {
        if (readonly) throw new ReadOnlyBufferException();
    }

    final int checkIndex(int index, int width) {
        if (index < 0 || index > limit - width) throw new IndexOutOfBoundsException();
        return base + index;
    }

    final int nextGet(int width) {
        if (width > remaining()) throw new BufferUnderflowException();
        int index = position;
        position += width;
        return base + index;
    }

    final int nextPut(int width) {
        checkWritable();
        if (width > remaining()) throw new BufferOverflowException();
        int index = position;
        position += width;
        return base + index;
    }

    final void copyState(Buffer source) {
        position = source.position;
        limit = source.limit;
        mark = source.mark;
    }

    public final Buffer mark() {
        mark = position;
        return this;
    }

    public final Buffer reset() {
        if (mark < 0) throw new InvalidMarkException();
        position = mark;
        return this;
    }

    public abstract boolean hasArray();
    public abstract Object array();
    public abstract int arrayOffset();

    public final int limit() {
        return limit;
    }

    public final int remaining() {
        return limit - position;
    }

    public final int position() {
        return position;
    }

    public final int capacity() {
        return capacity;
    }

    public final Buffer limit(int newLimit) {
        if (newLimit < 0 || newLimit > capacity) throw new IllegalArgumentException();
        limit = newLimit;
        if (position > limit) position = limit;
        if (mark > limit) mark = -1;
        return this;
    }

    public final Buffer position(int newPosition) {
        if (newPosition < 0 || newPosition > limit) throw new IllegalArgumentException();
        position = newPosition;
        if (mark > position) mark = -1;
        return this;
    }

    public final boolean hasRemaining() {
        return remaining() > 0;
    }

    public final Buffer clear() {
        mark = -1;
        position = 0;
        limit = capacity;
        return this;
    }

    public final Buffer flip() {
        limit = position;
        mark = -1;
        position = 0;
        return this;
    }

    public final Buffer rewind() {
        mark = -1;
        position = 0;
        return this;
    }

    public boolean isReadOnly() {
        return readonly;
    }

    public boolean isDirect() {
        return direct;
    }
}
