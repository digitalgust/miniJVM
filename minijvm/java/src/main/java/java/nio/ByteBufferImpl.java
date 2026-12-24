/* SPDX-License-Identifier: MIT */

package java.nio;

final class ByteBufferImpl extends ByteBuffer {
    private final byte[] bytes;

    ByteBufferImpl(byte[] bytes, int base, int capacity, boolean readOnly, boolean direct) {
        super(readOnly);
        this.bytes = bytes;
        this.base = base;
        this.capacity = limit = capacity;
        this.direct = direct;
    }

    public boolean hasArray() {
        return !direct && !readonly;
    }

    public byte[] array() {
        if (direct) throw new UnsupportedOperationException();
        checkWritable();
        return bytes;
    }

    public int arrayOffset() {
        array();
        return base;
    }

    // JDK byte-buffer copies start big-endian. Typed views capture the order at creation.
    public ByteBuffer slice() {
        return new ByteBufferImpl(bytes, base + position, remaining(), readonly, direct);
    }

    public ByteBuffer duplicate() {
        ByteBuffer b = new ByteBufferImpl(bytes, base, capacity, readonly, direct);
        b.copyState(this);
        return b;
    }

    public ByteBuffer asReadOnlyBuffer() {
        ByteBuffer b = duplicate();
        b.readonly = true;
        return b;
    }

    public ByteBuffer compact() {
        checkWritable();
        int n = remaining();
        System.arraycopy(bytes, base + position, bytes, base, n);
        clear();
        position = n;
        return this;
    }

    public byte get() {
        return bytes[nextGet(1)];
    }

    public byte get(int index) {
        return bytes[checkIndex(index, 1)];
    }

    public ByteBuffer put(byte value) {
        bytes[nextPut(1)] = value;
        return this;
    }

    public ByteBuffer put(int index, byte value) {
        checkWritable();
        bytes[checkIndex(index, 1)] = value;
        return this;
    }

    public ByteBuffer get(byte[] dst, int offset, int length) {
        checkBounds(offset, length, dst.length);
        if (length > remaining()) throw new BufferUnderflowException();
        System.arraycopy(bytes, base + position, dst, offset, length);
        position += length;
        return this;
    }

    public ByteBuffer put(byte[] src, int offset, int length) {
        checkWritable();
        checkBounds(offset, length, src.length);
        if (length > remaining()) throw new BufferOverflowException();
        System.arraycopy(src, offset, bytes, base + position, length);
        position += length;
        return this;
    }

    public ByteBuffer put(ByteBuffer src) {
        checkWritable();
        if (src == this) throw new IllegalArgumentException();
        int n = src.remaining();
        if (n > remaining()) throw new BufferOverflowException();
        src.get(bytes, base + position, n);
        position += n;
        return this;
    }

    public CharBuffer asCharBuffer() {
        return new CharBufferImpl(null, bytes, base + position, remaining() / 2, readonly, direct, big);
    }

    public char getChar() {
        return BufferBits.getChar(bytes, nextGet(2), big);
    }

    public char getChar(int index) {
        return BufferBits.getChar(bytes, checkIndex(index, 2), big);
    }

    public ByteBuffer putChar(char value) {
        BufferBits.putChar(bytes, nextPut(2), value, big);
        return this;
    }

    public ByteBuffer putChar(int index, char value) {
        checkWritable();
        BufferBits.putChar(bytes, checkIndex(index, 2), value, big);
        return this;
    }

    public ShortBuffer asShortBuffer() {
        return new ShortBufferImpl(null, bytes, base + position, remaining() / 2, readonly, direct, big);
    }

    public short getShort() {
        return BufferBits.getShort(bytes, nextGet(2), big);
    }

    public short getShort(int index) {
        return BufferBits.getShort(bytes, checkIndex(index, 2), big);
    }

    public ByteBuffer putShort(short value) {
        BufferBits.putShort(bytes, nextPut(2), value, big);
        return this;
    }

    public ByteBuffer putShort(int index, short value) {
        checkWritable();
        BufferBits.putShort(bytes, checkIndex(index, 2), value, big);
        return this;
    }

    public IntBuffer asIntBuffer() {
        return new IntBufferImpl(null, bytes, base + position, remaining() / 4, readonly, direct, big);
    }

    public int getInt() {
        return BufferBits.getInt(bytes, nextGet(4), big);
    }

    public int getInt(int index) {
        return BufferBits.getInt(bytes, checkIndex(index, 4), big);
    }

    public ByteBuffer putInt(int value) {
        BufferBits.putInt(bytes, nextPut(4), value, big);
        return this;
    }

    public ByteBuffer putInt(int index, int value) {
        checkWritable();
        BufferBits.putInt(bytes, checkIndex(index, 4), value, big);
        return this;
    }

    public LongBuffer asLongBuffer() {
        return new LongBufferImpl(null, bytes, base + position, remaining() / 8, readonly, direct, big);
    }

    public long getLong() {
        return BufferBits.getLong(bytes, nextGet(8), big);
    }

    public long getLong(int index) {
        return BufferBits.getLong(bytes, checkIndex(index, 8), big);
    }

    public ByteBuffer putLong(long value) {
        BufferBits.putLong(bytes, nextPut(8), value, big);
        return this;
    }

    public ByteBuffer putLong(int index, long value) {
        checkWritable();
        BufferBits.putLong(bytes, checkIndex(index, 8), value, big);
        return this;
    }

    public FloatBuffer asFloatBuffer() {
        return new FloatBufferImpl(null, bytes, base + position, remaining() / 4, readonly, direct, big);
    }

    public float getFloat() {
        return BufferBits.getFloat(bytes, nextGet(4), big);
    }

    public float getFloat(int index) {
        return BufferBits.getFloat(bytes, checkIndex(index, 4), big);
    }

    public ByteBuffer putFloat(float value) {
        BufferBits.putFloat(bytes, nextPut(4), value, big);
        return this;
    }

    public ByteBuffer putFloat(int index, float value) {
        checkWritable();
        BufferBits.putFloat(bytes, checkIndex(index, 4), value, big);
        return this;
    }

    public DoubleBuffer asDoubleBuffer() {
        return new DoubleBufferImpl(null, bytes, base + position, remaining() / 8, readonly, direct, big);
    }

    public double getDouble() {
        return BufferBits.getDouble(bytes, nextGet(8), big);
    }

    public double getDouble(int index) {
        return BufferBits.getDouble(bytes, checkIndex(index, 8), big);
    }

    public ByteBuffer putDouble(double value) {
        BufferBits.putDouble(bytes, nextPut(8), value, big);
        return this;
    }

    public ByteBuffer putDouble(int index, double value) {
        checkWritable();
        BufferBits.putDouble(bytes, checkIndex(index, 8), value, big);
        return this;
    }
}
