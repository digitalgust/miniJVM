/* Copyright (c) 2008-2015, Avian Contributors

   Permission to use, copy, modify, and/or distribute this software
   for any purpose with or without fee is hereby granted, provided
   that the above copyright notice and this permission notice appear
   in all copies.

   There is NO WARRANTY for this software.  See license.txt for
   details. */

package java.nio;

final class IntBufferImpl extends IntBuffer {
    // Exactly one array is present. All positions and limits count int elements.
    private final int[] array;
    private final byte[] bytes;
    private final boolean big;

    IntBufferImpl(int[] array, byte[] bytes, int base, int capacity,
                  boolean readOnly, boolean direct, boolean big) {
        super(readOnly, capacity);
        this.array = array;
        this.bytes = bytes;
        this.base = base;
        this.direct = direct;
        this.big = big;
    }

    private int offset(int index) {
        return base + (bytes == null ? index : index * 4);
    }

    public ByteOrder order() {
        return big ? ByteOrder.BIG_ENDIAN : ByteOrder.LITTLE_ENDIAN;
    }

    public boolean hasArray() {
        return array != null && !readonly;
    }

    public int[] array() {
        if (array == null) throw new UnsupportedOperationException();
        checkWritable();
        return array;
    }

    public int arrayOffset() {
        array();
        return base;
    }

    public IntBuffer slice() {
        return new IntBufferImpl(array, bytes, offset(position), remaining(), readonly, direct, big);
    }

    public IntBuffer duplicate() {
        IntBuffer b = new IntBufferImpl(array, bytes, base, capacity, readonly, direct, big);
        b.copyState(this);
        return b;
    }

    public IntBuffer asReadOnlyBuffer() {
        IntBuffer b = duplicate();
        b.readonly = true;
        return b;
    }

    protected int doGet(int index) {
        if (array != null) return array[base + index];
        return BufferBits.getInt(bytes, base + index * 4, big);
    }

    protected void doPut(int index, int value) {
        if (array != null) array[base + index] = value;
        else BufferBits.putInt(bytes, base + index * 4, value, big);
    }

    public IntBuffer compact() {
        checkWritable();
        int n = remaining();
        if (array != null) System.arraycopy(array, base + position, array, base, n);
        else System.arraycopy(bytes, offset(position), bytes, base, n * 4);
        clear();
        position = n;
        return this;
    }

    public IntBuffer get(int[] dst, int start, int length) {
        checkBounds(start, length, dst.length);
        if (length > remaining()) throw new BufferUnderflowException();
        if (array != null) System.arraycopy(array, base + position, dst, start, length);
        else for (int i = 0; i < length; i++) dst[start + i] = doGet(position + i);
        position += length;
        return this;
    }

    public IntBuffer put(int[] src, int start, int length) {
        checkWritable();
        checkBounds(start, length, src.length);
        if (length > remaining()) throw new BufferOverflowException();
        if (array != null) System.arraycopy(src, start, array, base + position, length);
        else for (int i = 0; i < length; i++) doPut(position + i, src[start + i]);
        position += length;
        return this;
    }

    public IntBuffer put(IntBuffer src) {
        checkWritable();
        if (src == this) throw new IllegalArgumentException();
        int n = src.remaining();
        if (n > remaining()) throw new BufferOverflowException();
        if (array != null) {
            src.get(array, base + position, n);
        } else if (src instanceof IntBufferImpl && ((IntBufferImpl) src).bytes != null) {
            IntBufferImpl view = (IntBufferImpl) src;
            BufferBits.copy(view.bytes, view.offset(view.position), bytes, offset(position),
                    n, 4, big != view.big);
            src.position += n;
        } else {
            for (int i = 0; i < n; i++) doPut(position + i, src.get());
        }
        position += n;
        return this;
    }
}
