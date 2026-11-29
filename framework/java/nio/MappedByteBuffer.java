package java.nio;

public abstract class MappedByteBuffer extends ByteBuffer {
    MappedByteBuffer(long address, int capacity, byte[] hb, int offset, boolean readOnly) {
        super(address, capacity, hb, offset);
        this.isReadOnly = readOnly;
    }

    public final boolean isLoaded() {
        return true;
    }

    public final MappedByteBuffer load() {
        return this;
    }

    public final MappedByteBuffer force() {
        return this;
    }

    public static MappedByteBuffer wrapMapped(byte[] data, boolean readOnly) {
        return new HeapMappedByteBuffer(data, 0, data.length, 0, data.length, readOnly);
    }

    private static final class HeapMappedByteBuffer extends MappedByteBuffer {
        HeapMappedByteBuffer(byte[] array, int arrayOffset, int capacity, int pos, int lim, boolean readOnly) {
            super(0L, capacity, array, arrayOffset, readOnly);
            limit(lim);
            position(pos);
        }

        @Override public boolean isReadOnly() { return isReadOnly; }
        @Override public boolean isDirect() { return false; }

        @Override public ByteBuffer slice() {
            int rem = remaining();
            return new HeapMappedByteBuffer(hb, offset + position(), rem, 0, rem, isReadOnly);
        }

        @Override public ByteBuffer duplicate() {
            HeapMappedByteBuffer copy = new HeapMappedByteBuffer(hb, offset, capacity(), position(), limit(), isReadOnly);
            copy.mark = mark;
            return copy;
        }

        @Override public ByteBuffer asReadOnlyBuffer() {
            HeapMappedByteBuffer copy = new HeapMappedByteBuffer(hb, offset, capacity(), position(), limit(), true);
            copy.mark = mark;
            return copy;
        }

        @Override public ByteBuffer compact() {
            if (isReadOnly) throw new ReadOnlyBufferException();
            int rem = remaining();
            if (rem > 0 && position() > 0) System.arraycopy(hb, offset + position(), hb, offset, rem);
            position(rem);
            limit(capacity());
            mark = -1;
            return this;
        }

        @Override public byte get() {
            if (position() >= limit()) throw new BufferUnderflowException();
            byte b = hb[offset + position()];
            position(position() + 1);
            return b;
        }

        @Override public ByteBuffer put(byte b) {
            if (isReadOnly) throw new ReadOnlyBufferException();
            if (position() >= limit()) throw new BufferOverflowException();
            hb[offset + position()] = b;
            position(position() + 1);
            return this;
        }

        @Override public byte get(int index) {
            if (index < 0 || index >= limit()) throw new IndexOutOfBoundsException();
            return hb[offset + index];
        }

        @Override public ByteBuffer put(int index, byte b) {
            if (isReadOnly) throw new ReadOnlyBufferException();
            if (index < 0 || index >= limit()) throw new IndexOutOfBoundsException();
            hb[offset + index] = b;
            return this;
        }
    }
}
