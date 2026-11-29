package java.nio;

public class DirectByteBuffer extends ByteBuffer {
    public DirectByteBuffer(int capacity) {
        this(nAllocate(capacity), capacity);
    }

    public DirectByteBuffer(long address, int capacity) {
        super(address, capacity, null, 0);
    }

    private DirectByteBuffer(long address, int capacity, int pos, int lim, boolean readOnly) {
        super(address, capacity, null, 0);
        limit(lim);
        position(pos);
        this.isReadOnly = readOnly;
    }

    // Backed by a real host allocation so GetDirectBufferAddress() stays valid.
    // Never freed; direct buffers are few and long-lived.
    private static native long nAllocate(int capacity);
    private static native byte nGet(long address, int index);
    private static native void nPut(long address, int index, byte b);
    private static native void nGetArray(long address, int index, byte[] dst, int offset, int length);
    private static native void nPutArray(long address, int index, byte[] src, int offset, int length);

    @Override
    public boolean isReadOnly() { return isReadOnly; }

    @Override
    public boolean isDirect() { return true; }

    @Override
    public ByteBuffer slice() {
        int rem = remaining();
        return new DirectByteBuffer(address + position(), rem, 0, rem, isReadOnly);
    }

    @Override
    public ByteBuffer duplicate() {
        DirectByteBuffer copy = new DirectByteBuffer(address, capacity(), position(), limit(), isReadOnly);
        copy.mark = mark;
        return copy;
    }

    @Override
    public ByteBuffer asReadOnlyBuffer() {
        DirectByteBuffer copy = new DirectByteBuffer(address, capacity(), position(), limit(), true);
        copy.mark = mark;
        return copy;
    }

    @Override
    public ByteBuffer compact() {
        if (isReadOnly) throw new ReadOnlyBufferException();
        int rem = remaining();
        if (rem > 0 && position() > 0) {
            byte[] tmp = new byte[rem];
            nGetArray(address, position(), tmp, 0, rem);
            nPutArray(address, 0, tmp, 0, rem);
        }
        position(rem);
        limit(capacity());
        mark = -1;
        return this;
    }

    @Override
    public byte get() {
        if (position() >= limit()) throw new BufferUnderflowException();
        byte b = nGet(address, position());
        position(position() + 1);
        return b;
    }

    @Override
    public ByteBuffer put(byte b) {
        if (isReadOnly) throw new ReadOnlyBufferException();
        if (position() >= limit()) throw new BufferOverflowException();
        nPut(address, position(), b);
        position(position() + 1);
        return this;
    }

    @Override
    public byte get(int index) {
        if (index < 0 || index >= limit()) throw new IndexOutOfBoundsException();
        return nGet(address, index);
    }

    @Override
    public ByteBuffer put(int index, byte b) {
        if (isReadOnly) throw new ReadOnlyBufferException();
        if (index < 0 || index >= limit()) throw new IndexOutOfBoundsException();
        nPut(address, index, b);
        return this;
    }

    @Override
    public ByteBuffer get(byte[] dst, int offset, int length) {
        if (offset < 0 || length < 0 || offset > dst.length - length) throw new IndexOutOfBoundsException();
        if (length > remaining()) throw new BufferUnderflowException();
        nGetArray(address, position(), dst, offset, length);
        position(position() + length);
        return this;
    }

    @Override
    public ByteBuffer put(byte[] src, int offset, int length) {
        if (isReadOnly) throw new ReadOnlyBufferException();
        if (offset < 0 || length < 0 || offset > src.length - length) throw new IndexOutOfBoundsException();
        if (length > remaining()) throw new BufferOverflowException();
        nPutArray(address, position(), src, offset, length);
        position(position() + length);
        return this;
    }
}
