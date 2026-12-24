/* Copyright (c) 2008-2015, Avian Contributors

   Permission to use, copy, modify, and/or distribute this software
   for any purpose with or without fee is hereby granted, provided
   that the above copyright notice and this permission notice appear
   in all copies.

   There is NO WARRANTY for this software.  See license.txt for
   details. */

package java.nio;

final class CharBufferImpl extends CharBuffer {
    // Exactly one array is present. All positions and limits count char elements.
    private final char[] array;
    private final byte[] bytes;
    private final boolean big;

    CharBufferImpl(char[] array, byte[] bytes, int base, int capacity,
                  boolean readOnly, boolean direct, boolean big) {
        super(readOnly, capacity);
        this.array = array;
        this.bytes = bytes;
        this.base = base;
        this.direct = direct;
        this.big = big;
    }

    private int offset(int index) {
        return base + (bytes == null ? index : index * 2);
    }

    public ByteOrder order() {
        return big ? ByteOrder.BIG_ENDIAN : ByteOrder.LITTLE_ENDIAN;
    }

    public boolean hasArray() {
        return array != null && !readonly;
    }

    public char[] array() {
        if (array == null) throw new UnsupportedOperationException();
        checkWritable();
        return array;
    }

    public int arrayOffset() {
        array();
        return base;
    }

    public CharBuffer slice() {
        return new CharBufferImpl(array, bytes, offset(position), remaining(), readonly, direct, big);
    }

    public CharBuffer duplicate() {
        CharBuffer b = new CharBufferImpl(array, bytes, base, capacity, readonly, direct, big);
        b.copyState(this);
        return b;
    }

    public CharBuffer asReadOnlyBuffer() {
        CharBuffer b = duplicate();
        b.readonly = true;
        return b;
    }

    protected char doGet(int index) {
        if (array != null) return array[base + index];
        return BufferBits.getChar(bytes, base + index * 2, big);
    }

    protected void doPut(int index, char value) {
        if (array != null) array[base + index] = value;
        else BufferBits.putChar(bytes, base + index * 2, value, big);
    }

    public CharBuffer compact() {
        checkWritable();
        int n = remaining();
        if (array != null) System.arraycopy(array, base + position, array, base, n);
        else System.arraycopy(bytes, offset(position), bytes, base, n * 2);
        clear();
        position = n;
        return this;
    }

    public CharBuffer get(char[] dst, int start, int length) {
        checkBounds(start, length, dst.length);
        if (length > remaining()) throw new BufferUnderflowException();
        if (array != null) System.arraycopy(array, base + position, dst, start, length);
        else for (int i = 0; i < length; i++) dst[start + i] = doGet(position + i);
        position += length;
        return this;
    }

    public CharBuffer put(char[] src, int start, int length) {
        checkWritable();
        checkBounds(start, length, src.length);
        if (length > remaining()) throw new BufferOverflowException();
        if (array != null) System.arraycopy(src, start, array, base + position, length);
        else for (int i = 0; i < length; i++) doPut(position + i, src[start + i]);
        position += length;
        return this;
    }

    public CharBuffer put(CharBuffer src) {
        checkWritable();
        if (src == this) throw new IllegalArgumentException();
        int n = src.remaining();
        if (n > remaining()) throw new BufferOverflowException();
        if (array != null) {
            src.get(array, base + position, n);
        } else if (src instanceof CharBufferImpl && ((CharBufferImpl) src).bytes != null) {
            CharBufferImpl view = (CharBufferImpl) src;
            BufferBits.copy(view.bytes, view.offset(view.position), bytes, offset(position),
                    n, 2, big != view.big);
            src.position += n;
        } else {
            for (int i = 0; i < n; i++) doPut(position + i, src.get());
        }
        position += n;
        return this;
    }
}
