/* Copyright (c) 2008-2015, Avian Contributors

   Permission to use, copy, modify, and/or distribute this software
   for any purpose with or without fee is hereby granted, provided
   that the above copyright notice and this permission notice appear
   in all copies.

   There is NO WARRANTY for this software.  See license.txt for
   details. */

package java.nio;

final class LongBufferImpl extends LongBuffer {
    // Exactly one array is present. All positions and limits count long elements.
    private final long[] array;
    private final byte[] bytes;
    private final boolean big;

    LongBufferImpl(long[] array, byte[] bytes, int base, int capacity,
                  boolean readOnly, boolean direct, boolean big) {
        super(readOnly, capacity);
        this.array = array;
        this.bytes = bytes;
        this.base = base;
        this.direct = direct;
        this.big = big;
    }

    private int offset(int index) {
        return base + (bytes == null ? index : index * 8);
    }

    public ByteOrder order() {
        return big ? ByteOrder.BIG_ENDIAN : ByteOrder.LITTLE_ENDIAN;
    }

    public boolean hasArray() {
        return array != null && !readonly;
    }

    public long[] array() {
        if (array == null) throw new UnsupportedOperationException();
        checkWritable();
        return array;
    }

    public int arrayOffset() {
        array();
        return base;
    }

    public LongBuffer slice() {
        return new LongBufferImpl(array, bytes, offset(position), remaining(), readonly, direct, big);
    }

    public LongBuffer duplicate() {
        LongBuffer b = new LongBufferImpl(array, bytes, base, capacity, readonly, direct, big);
        b.copyState(this);
        return b;
    }

    public LongBuffer asReadOnlyBuffer() {
        LongBuffer b = duplicate();
        b.readonly = true;
        return b;
    }

    protected long doGet(int index) {
        if (array != null) return array[base + index];
        return BufferBits.getLong(bytes, base + index * 8, big);
    }

    protected void doPut(int index, long value) {
        if (array != null) array[base + index] = value;
        else BufferBits.putLong(bytes, base + index * 8, value, big);
    }

    public LongBuffer compact() {
        checkWritable();
        int n = remaining();
        if (array != null) System.arraycopy(array, base + position, array, base, n);
        else System.arraycopy(bytes, offset(position), bytes, base, n * 8);
        clear();
        position = n;
        return this;
    }

    public LongBuffer get(long[] dst, int start, int length) {
        checkBounds(start, length, dst.length);
        if (length > remaining()) throw new BufferUnderflowException();
        if (array != null) System.arraycopy(array, base + position, dst, start, length);
        else for (int i = 0; i < length; i++) dst[start + i] = doGet(position + i);
        position += length;
        return this;
    }

    public LongBuffer put(long[] src, int start, int length) {
        checkWritable();
        checkBounds(start, length, src.length);
        if (length > remaining()) throw new BufferOverflowException();
        if (array != null) System.arraycopy(src, start, array, base + position, length);
        else for (int i = 0; i < length; i++) doPut(position + i, src[start + i]);
        position += length;
        return this;
    }

    public LongBuffer put(LongBuffer src) {
        checkWritable();
        if (src == this) throw new IllegalArgumentException();
        int n = src.remaining();
        if (n > remaining()) throw new BufferOverflowException();
        if (array != null) {
            src.get(array, base + position, n);
        } else if (src instanceof LongBufferImpl && ((LongBufferImpl) src).bytes != null) {
            LongBufferImpl view = (LongBufferImpl) src;
            BufferBits.copy(view.bytes, view.offset(view.position), bytes, offset(position),
                    n, 8, big != view.big);
            src.position += n;
        } else {
            for (int i = 0; i < n; i++) doPut(position + i, src.get());
        }
        position += n;
        return this;
    }
}
