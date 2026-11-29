package java.nio;

public abstract class ByteBuffer extends Buffer implements Comparable<ByteBuffer> {
    final byte[] hb;
    final int offset;
    boolean isReadOnly;
    ByteOrder order = ByteOrder.BIG_ENDIAN;

    ByteBuffer(long address, int capacity, byte[] hb, int offset) {
        super(address, capacity);
        this.hb = hb;
        this.offset = offset;
    }

    public static ByteBuffer allocate(int capacity) {
        if (capacity < 0) throw new IllegalArgumentException();
        return new ByteArrayBuffer(capacity, false);
    }

    public static ByteBuffer allocateDirect(int capacity) {
        if (capacity < 0) throw new IllegalArgumentException();
        return new DirectByteBuffer(capacity);
    }

    public static ByteBuffer wrap(byte[] array, int offset, int length) {
        try {
            return new ByteArrayBuffer(array, offset, length, false);
        } catch (IllegalArgumentException x) {
            throw new IndexOutOfBoundsException();
        }
    }

    public static ByteBuffer wrap(byte[] array) {
        return wrap(array, 0, array.length);
    }

    public final ByteOrder order() {
        return order;
    }

    public final ByteBuffer order(ByteOrder bo) {
        order = (bo == null ? ByteOrder.LITTLE_ENDIAN : bo);
        return this;
    }

    public abstract ByteBuffer slice();
    public abstract ByteBuffer duplicate();
    public abstract ByteBuffer asReadOnlyBuffer();
    public abstract ByteBuffer compact();
    public abstract byte get();
    public abstract ByteBuffer put(byte b);
    public abstract byte get(int index);
    public abstract ByteBuffer put(int index, byte b);

    private long readNumber(int index, int bytes, ByteOrder bo) {
        if (index < 0 || index > limit() - bytes) throw new IndexOutOfBoundsException();
        long value = 0;
        for (int i = 0; i < bytes; i++) {
            int at = bo == ByteOrder.BIG_ENDIAN ? index + i : index + bytes - 1 - i;
            value = (value << 8) | (get(at) & 255L);
        }
        return value;
    }

    private long readNumber(int index, int bytes) {
        return readNumber(index, bytes, order);
    }

    private long readNumber(int bytes) {
        if (remaining() < bytes) throw new BufferUnderflowException();
        long value = readNumber(position(), bytes);
        position(position() + bytes);
        return value;
    }

    public short getShort(int index) { return (short) readNumber(index, 2); }
    public short getShort() { return (short) readNumber(2); }
    public char getChar(int index) { return (char) readNumber(index, 2); }
    public char getChar() { return (char) readNumber(2); }
    public int getInt(int index) { return (int) readNumber(index, 4); }
    public int getInt() { return (int) readNumber(4); }
    public long getLong(int index) { return readNumber(index, 8); }
    public long getLong() { return readNumber(8); }
    public float getFloat(int index) { return Float.intBitsToFloat(getInt(index)); }
    public float getFloat() { return Float.intBitsToFloat(getInt()); }
    public double getDouble(int index) { return Double.longBitsToDouble(getLong(index)); }
    public double getDouble() { return Double.longBitsToDouble(getLong()); }

    private ByteBuffer writeNumber(int index, long value, int bytes, ByteOrder bo) {
        if (isReadOnly()) throw new ReadOnlyBufferException();
        if (index < 0 || index > limit() - bytes) throw new IndexOutOfBoundsException();
        for (int i = 0; i < bytes; i++) {
            int at = bo == ByteOrder.BIG_ENDIAN ? index + bytes - 1 - i : index + i;
            put(at, (byte) (value >>> (i * 8)));
        }
        return this;
    }

    private ByteBuffer writeNumber(int index, long value, int bytes) {
        return writeNumber(index, value, bytes, order);
    }

    private ByteBuffer writeNumber(long value, int bytes) {
        if (isReadOnly()) throw new ReadOnlyBufferException();
        if (remaining() < bytes) throw new BufferOverflowException();
        int index = position();
        writeNumber(index, value, bytes);
        position(index + bytes);
        return this;
    }

    public ByteBuffer putShort(int index, short value) { return writeNumber(index, value, 2); }
    public ByteBuffer putShort(short value) { return writeNumber(value, 2); }
    public ByteBuffer putChar(int index, char value) { return writeNumber(index, value, 2); }
    public ByteBuffer putChar(char value) { return writeNumber(value, 2); }
    public ByteBuffer putInt(int index, int value) { return writeNumber(index, value, 4); }
    public ByteBuffer putInt(int value) { return writeNumber(value, 4); }
    public ByteBuffer putLong(int index, long value) { return writeNumber(index, value, 8); }
    public ByteBuffer putLong(long value) { return writeNumber(value, 8); }
    public ByteBuffer putFloat(int index, float value) { return putInt(index, Float.floatToRawIntBits(value)); }
    public ByteBuffer putFloat(float value) { return putInt(Float.floatToRawIntBits(value)); }
    public ByteBuffer putDouble(int index, double value) { return putLong(index, Double.doubleToRawLongBits(value)); }
    public ByteBuffer putDouble(double value) { return putLong(Double.doubleToRawLongBits(value)); }

    public ByteBuffer get(byte[] dst, int offset, int length) {
        if (offset < 0 || length < 0 || offset > dst.length - length) throw new IndexOutOfBoundsException();
        if (length > remaining()) throw new BufferUnderflowException();
        for (int i = 0; i < length; i++) {
            dst[offset + i] = get();
        }
        return this;
    }

    public ByteBuffer get(byte[] dst) {
        return get(dst, 0, dst.length);
    }

    public ByteBuffer put(ByteBuffer src) {
        if (src == this) throw new IllegalArgumentException("src == this");
        if (isReadOnly()) throw new ReadOnlyBufferException();
        int n = src.remaining();
        if (n > remaining()) throw new BufferOverflowException();
        for (int i = 0; i < n; i++) {
            put(src.get());
        }
        return this;
    }

    public ByteBuffer put(byte[] src, int offset, int length) {
        if (offset < 0 || length < 0 || offset > src.length - length) throw new IndexOutOfBoundsException();
        if (isReadOnly()) throw new ReadOnlyBufferException();
        if (length > remaining()) throw new BufferOverflowException();
        for (int i = 0; i < length; i++) {
            put(src[offset + i]);
        }
        return this;
    }

    public final ByteBuffer put(byte[] src) {
        return put(src, 0, src.length);
    }

    public final byte[] array() {
        if (hb == null) throw new UnsupportedOperationException();
        if (isReadOnly) throw new ReadOnlyBufferException();
        return hb;
    }

    public final int arrayOffset() {
        if (hb == null) throw new UnsupportedOperationException();
        if (isReadOnly) throw new ReadOnlyBufferException();
        return offset;
    }

    public final boolean hasArray() {
        return (hb != null) && !isReadOnly;
    }

    public CharBuffer asCharBuffer() {
        return new ByteBufferAsCharBuffer(this.slice(), order, isReadOnly());
    }

    public ShortBuffer asShortBuffer() {
        return new ByteBufferAsShortBuffer(this.slice(), order, isReadOnly());
    }

    public IntBuffer asIntBuffer() {
        return new ByteBufferAsIntBuffer(this.slice(), order, isReadOnly());
    }

    public FloatBuffer asFloatBuffer() {
        return new ByteBufferAsFloatBuffer(this.slice(), order, isReadOnly());
    }

    @Override
    public boolean equals(Object ob) {
        if (this == ob) return true;
        if (!(ob instanceof ByteBuffer)) return false;
        ByteBuffer that = (ByteBuffer) ob;
        int n = remaining();
        if (n != that.remaining()) return false;
        for (int i = 0, p = position(), q = that.position(); i < n; i++, p++, q++) {
            if (get(p) != that.get(q)) return false;
        }
        return true;
    }

    @Override
    public int hashCode() {
        int h = 1;
        for (int i = limit() - 1, p = position(); i >= p; i--) {
            h = 31 * h + get(i);
        }
        return h;
    }

    @Override
    public int compareTo(ByteBuffer that) {
        int n = this.position() + Math.min(this.remaining(), that.remaining());
        for (int i = this.position(), j = that.position(); i < n; i++, j++) {
            int cmp = Byte.compare(this.get(i), that.get(j));
            if (cmp != 0) return cmp;
        }
        return this.remaining() - that.remaining();
    }

    private static final class ByteBufferAsCharBuffer extends CharBuffer {
        private final ByteBuffer bb;
        private final ByteOrder viewOrder;

        ByteBufferAsCharBuffer(ByteBuffer bb, ByteOrder order, boolean readOnly) {
            super(bb.address, bb.capacity() >> 1, null, 0, readOnly);
            this.bb = bb;
            this.viewOrder = order;
        }

        @Override public boolean isDirect() { return bb.isDirect(); }
        @Override public ByteOrder order() { return viewOrder; }

        @Override public CharBuffer slice() {
            ByteBuffer sub = bb.duplicate();
            sub.position(position() << 1);
            sub.limit(limit() << 1);
            return new ByteBufferAsCharBuffer(sub.slice(), viewOrder, isReadOnly);
        }

        @Override public CharBuffer duplicate() {
            ByteBufferAsCharBuffer copy = new ByteBufferAsCharBuffer(bb, viewOrder, isReadOnly);
            copy.limit(limit());
            copy.position(position());
            copy.mark = mark;
            return copy;
        }

        @Override public CharBuffer asReadOnlyBuffer() {
            ByteBufferAsCharBuffer copy = new ByteBufferAsCharBuffer(bb, viewOrder, true);
            copy.limit(limit());
            copy.position(position());
            copy.mark = mark;
            return copy;
        }

        @Override public char get() {
            if (!hasRemaining()) throw new BufferUnderflowException();
            char c = get(position());
            position(position() + 1);
            return c;
        }

        @Override public char get(int index) {
            if (index < 0 || index >= limit()) throw new IndexOutOfBoundsException();
            return (char) bb.readNumber(index << 1, 2, viewOrder);
        }

        @Override public CharBuffer put(char c) {
            if (isReadOnly) throw new ReadOnlyBufferException();
            if (!hasRemaining()) throw new BufferOverflowException();
            put(position(), c);
            position(position() + 1);
            return this;
        }

        @Override public CharBuffer put(int index, char c) {
            if (isReadOnly) throw new ReadOnlyBufferException();
            if (index < 0 || index >= limit()) throw new IndexOutOfBoundsException();
            bb.writeNumber(index << 1, c, 2, viewOrder);
            return this;
        }

        @Override public CharBuffer compact() {
            if (isReadOnly) throw new ReadOnlyBufferException();
            int rem = remaining();
            int pos = position();
            for (int i = 0; i < rem; i++) put(i, get(pos + i));
            position(rem);
            limit(capacity());
            mark = -1;
            return this;
        }

        @Override public CharBuffer subSequence(int start, int end) {
            if (start < 0 || end < start || end > remaining()) throw new IndexOutOfBoundsException();
            ByteBufferAsCharBuffer copy = new ByteBufferAsCharBuffer(bb, viewOrder, isReadOnly);
            copy.limit(position() + end);
            copy.position(position() + start);
            return copy;
        }
    }

    private static final class ByteBufferAsShortBuffer extends ShortBuffer {
        private final ByteBuffer bb;
        private final ByteOrder viewOrder;
        private final boolean readOnly;

        ByteBufferAsShortBuffer(ByteBuffer bb, ByteOrder order, boolean readOnly) {
            super(bb.address, bb.capacity() >> 1, null, 0);
            this.bb = bb;
            this.viewOrder = order;
            this.readOnly = readOnly;
        }

        @Override public boolean isDirect() { return bb.isDirect(); }
        @Override public boolean isReadOnly() { return readOnly; }

        @Override public short get() {
            if (!hasRemaining()) throw new BufferUnderflowException();
            short v = get(position());
            position(position() + 1);
            return v;
        }

        @Override public short get(int index) {
            if (index < 0 || index >= limit()) throw new IndexOutOfBoundsException();
            return (short) bb.readNumber(index << 1, 2, viewOrder);
        }

        @Override public ShortBuffer put(short s) {
            if (readOnly) throw new ReadOnlyBufferException();
            if (!hasRemaining()) throw new BufferOverflowException();
            put(position(), s);
            position(position() + 1);
            return this;
        }

        @Override public ShortBuffer put(int index, short s) {
            if (readOnly) throw new ReadOnlyBufferException();
            if (index < 0 || index >= limit()) throw new IndexOutOfBoundsException();
            bb.writeNumber(index << 1, s, 2, viewOrder);
            return this;
        }

        @Override public ShortBuffer get(short[] dst, int dstOffset, int len) {
            if (len > remaining()) throw new BufferUnderflowException();
            for (int i = 0; i < len; i++) dst[dstOffset + i] = get();
            return this;
        }

        @Override public ShortBuffer get(short[] dst) { return get(dst, 0, dst.length); }

        @Override public ShortBuffer put(short[] src, int srcOffset, int len) {
            if (readOnly) throw new ReadOnlyBufferException();
            if (len > remaining()) throw new BufferOverflowException();
            for (int i = 0; i < len; i++) put(src[srcOffset + i]);
            return this;
        }

        @Override public ShortBuffer put(short[] src) { return put(src, 0, src.length); }

        @Override public ShortBuffer slice() {
            ByteBuffer sub = bb.duplicate();
            sub.position(position() << 1);
            sub.limit(limit() << 1);
            return new ByteBufferAsShortBuffer(sub.slice(), viewOrder, readOnly);
        }

        @Override public ShortBuffer duplicate() {
            ByteBufferAsShortBuffer copy = new ByteBufferAsShortBuffer(bb, viewOrder, readOnly);
            copy.limit(limit());
            copy.position(position());
            copy.mark = mark;
            return copy;
        }
    }

    private static final class ByteBufferAsIntBuffer extends IntBuffer {
        private final ByteBuffer bb;
        private final ByteOrder viewOrder;
        private final boolean readOnly;

        ByteBufferAsIntBuffer(ByteBuffer bb, ByteOrder order, boolean readOnly) {
            super(bb.address, bb.capacity() >> 2, null, 0);
            this.bb = bb;
            this.viewOrder = order;
            this.readOnly = readOnly;
        }

        @Override public boolean isDirect() { return bb.isDirect(); }
        @Override public boolean isReadOnly() { return readOnly; }

        @Override public int get() {
            if (!hasRemaining()) throw new BufferUnderflowException();
            int v = get(position());
            position(position() + 1);
            return v;
        }

        @Override public int get(int index) {
            if (index < 0 || index >= limit()) throw new IndexOutOfBoundsException();
            return (int) bb.readNumber(index << 2, 4, viewOrder);
        }

        @Override public IntBuffer put(int value) {
            if (readOnly) throw new ReadOnlyBufferException();
            if (!hasRemaining()) throw new BufferOverflowException();
            put(position(), value);
            position(position() + 1);
            return this;
        }

        @Override public IntBuffer put(int index, int value) {
            if (readOnly) throw new ReadOnlyBufferException();
            if (index < 0 || index >= limit()) throw new IndexOutOfBoundsException();
            bb.writeNumber(index << 2, value, 4, viewOrder);
            return this;
        }

        @Override public IntBuffer get(int[] dst, int dstOffset, int len) {
            if (len > remaining()) throw new BufferUnderflowException();
            for (int i = 0; i < len; i++) dst[dstOffset + i] = get();
            return this;
        }

        @Override public IntBuffer get(int[] dst) { return get(dst, 0, dst.length); }

        @Override public IntBuffer put(int[] src, int srcOffset, int len) {
            if (readOnly) throw new ReadOnlyBufferException();
            if (len > remaining()) throw new BufferOverflowException();
            for (int i = 0; i < len; i++) put(src[srcOffset + i]);
            return this;
        }

        @Override public IntBuffer put(int[] src) { return put(src, 0, src.length); }

        @Override public IntBuffer slice() {
            ByteBuffer sub = bb.duplicate();
            sub.position(position() << 2);
            sub.limit(limit() << 2);
            return new ByteBufferAsIntBuffer(sub.slice(), viewOrder, readOnly);
        }

        @Override public IntBuffer duplicate() {
            ByteBufferAsIntBuffer copy = new ByteBufferAsIntBuffer(bb, viewOrder, readOnly);
            copy.limit(limit());
            copy.position(position());
            copy.mark = mark;
            return copy;
        }
    }

    private static final class ByteBufferAsFloatBuffer extends FloatBuffer {
        private final ByteBuffer bb;
        private final ByteOrder viewOrder;
        private final boolean readOnly;

        ByteBufferAsFloatBuffer(ByteBuffer bb, ByteOrder order, boolean readOnly) {
            super(bb.address, bb.capacity() >> 2, null, 0);
            this.bb = bb;
            this.viewOrder = order;
            this.readOnly = readOnly;
        }

        @Override public boolean isDirect() { return bb.isDirect(); }
        @Override public boolean isReadOnly() { return readOnly; }

        @Override public float get() {
            if (!hasRemaining()) throw new BufferUnderflowException();
            float v = get(position());
            position(position() + 1);
            return v;
        }

        @Override public float get(int index) {
            if (index < 0 || index >= limit()) throw new IndexOutOfBoundsException();
            return Float.intBitsToFloat((int) bb.readNumber(index << 2, 4, viewOrder));
        }

        @Override public FloatBuffer put(float value) {
            if (readOnly) throw new ReadOnlyBufferException();
            if (!hasRemaining()) throw new BufferOverflowException();
            put(position(), value);
            position(position() + 1);
            return this;
        }

        @Override public FloatBuffer put(int index, float value) {
            if (readOnly) throw new ReadOnlyBufferException();
            if (index < 0 || index >= limit()) throw new IndexOutOfBoundsException();
            bb.writeNumber(index << 2, Float.floatToRawIntBits(value), 4, viewOrder);
            return this;
        }

        @Override public FloatBuffer get(float[] dst, int dstOffset, int len) {
            if (len > remaining()) throw new BufferUnderflowException();
            for (int i = 0; i < len; i++) dst[dstOffset + i] = get();
            return this;
        }

        @Override public FloatBuffer get(float[] dst) { return get(dst, 0, dst.length); }

        @Override public FloatBuffer put(float[] src, int srcOffset, int len) {
            if (readOnly) throw new ReadOnlyBufferException();
            if (len > remaining()) throw new BufferOverflowException();
            for (int i = 0; i < len; i++) put(src[srcOffset + i]);
            return this;
        }

        @Override public FloatBuffer put(float[] src) { return put(src, 0, src.length); }

        @Override public FloatBuffer slice() {
            ByteBuffer sub = bb.duplicate();
            sub.position(position() << 2);
            sub.limit(limit() << 2);
            return new ByteBufferAsFloatBuffer(sub.slice(), viewOrder, readOnly);
        }

        @Override public FloatBuffer duplicate() {
            ByteBufferAsFloatBuffer copy = new ByteBufferAsFloatBuffer(bb, viewOrder, readOnly);
            copy.limit(limit());
            copy.position(position());
            copy.mark = mark;
            return copy;
        }
    }
}
