package java.nio;

class ByteArrayBuffer extends ByteBuffer {
    ByteArrayBuffer(int capacity, boolean isReadOnly) {
        this(new byte[capacity], 0, capacity, isReadOnly);
    }

    ByteArrayBuffer(byte[] array, int offset, int length, boolean isReadOnly) {
        super(0, array.length, array, 0);
        if (offset < 0 || length < 0 || offset > array.length - length)
            throw new IndexOutOfBoundsException();
        limit(offset + length);
        position(offset);
        this.isReadOnly = isReadOnly;
    }

    ByteArrayBuffer(byte[] array, int arrayOffset, int capacity, int pos, int lim, boolean isReadOnly) {
        super(0, capacity, array, arrayOffset);
        limit(lim);
        position(pos);
        this.isReadOnly = isReadOnly;
    }

    @Override
    public boolean isReadOnly() { return isReadOnly; }

    @Override
    public boolean isDirect() { return false; }

    @Override
    public ByteBuffer slice() {
        int rem = remaining();
        return new ByteArrayBuffer(hb, offset + position(), rem, 0, rem, isReadOnly);
    }

    @Override
    public ByteBuffer duplicate() {
        ByteArrayBuffer copy = new ByteArrayBuffer(hb, offset, capacity(), position(), limit(), isReadOnly);
        copy.mark = mark;
        return copy;
    }

    @Override
    public ByteBuffer asReadOnlyBuffer() {
        ByteArrayBuffer copy = new ByteArrayBuffer(hb, offset, capacity(), position(), limit(), true);
        copy.mark = mark;
        return copy;
    }

    @Override
    public ByteBuffer compact() {
        if (isReadOnly) throw new ReadOnlyBufferException();
        int rem = remaining();
        if (rem > 0 && position() > 0) {
            System.arraycopy(hb, offset + position(), hb, offset, rem);
        }
        position(rem);
        limit(capacity());
        mark = -1;
        return this;
    }

    @Override
    public byte get() {
        if (position() >= limit()) throw new BufferUnderflowException();
        byte b = hb[offset + position()];
        position(position() + 1);
        return b;
    }

    @Override
    public ByteBuffer put(byte b) {
        if (isReadOnly) throw new ReadOnlyBufferException();
        if (position() >= limit()) throw new BufferOverflowException();
        hb[offset + position()] = b;
        position(position() + 1);
        return this;
    }

    @Override
    public byte get(int index) {
        if (index < 0 || index >= limit()) throw new IndexOutOfBoundsException();
        return hb[offset + index];
    }

    @Override
    public ByteBuffer put(int index, byte b) {
        if (isReadOnly) throw new ReadOnlyBufferException();
        if (index < 0 || index >= limit()) throw new IndexOutOfBoundsException();
        hb[offset + index] = b;
        return this;
    }
}
