package java.nio;

import java.io.IOException;

public abstract class CharBuffer extends Buffer implements Comparable<CharBuffer>, Appendable, CharSequence, Readable {
    final char[] hb;
    final int offset;
    boolean isReadOnly;

    CharBuffer(long address, int capacity) {
        this(address, capacity, null, 0, false);
    }

    CharBuffer(long address, int capacity, char[] hb, int offset, boolean readOnly) {
        super(address, capacity);
        this.hb = hb;
        this.offset = offset;
        this.isReadOnly = readOnly;
    }

    public static CharBuffer allocate(int capacity) {
        if (capacity < 0) throw new IllegalArgumentException("capacity");
        return new SequenceBuffer(null, new char[capacity], 0, capacity, 0, capacity, false);
    }

    public static CharBuffer wrap(char[] array, int offset, int length) {
        if (array == null) throw new NullPointerException("array");
        if (offset < 0 || length < 0 || offset > array.length - length) throw new IndexOutOfBoundsException();
        return new SequenceBuffer(null, array, 0, array.length, offset, offset + length, false);
    }

    public static CharBuffer wrap(char[] array) {
        return wrap(array, 0, array.length);
    }

    public static CharBuffer wrap(CharSequence csq, int start, int end) {
        if (csq == null) throw new NullPointerException("sequence");
        if (start < 0 || end < start || end > csq.length()) throw new IndexOutOfBoundsException();
        return new SequenceBuffer(csq, null, 0, csq.length(), start, end, true);
    }

    public static CharBuffer wrap(CharSequence csq) {
        return wrap(csq, 0, csq.length());
    }

    public abstract CharBuffer slice();
    public abstract CharBuffer duplicate();
    public abstract CharBuffer asReadOnlyBuffer();
    public abstract char get();
    public abstract CharBuffer put(char c);
    public abstract char get(int index);
    public abstract CharBuffer put(int index, char c);
    public abstract CharBuffer compact();

    public CharBuffer get(char[] dst, int offset, int length) {
        if (dst == null) throw new NullPointerException("dst");
        if (offset < 0 || length < 0 || offset > dst.length - length) throw new IndexOutOfBoundsException();
        if (length > remaining()) throw new BufferUnderflowException();
        for (int i = 0; i < length; i++) dst[offset + i] = get();
        return this;
    }

    public CharBuffer get(char[] dst) {
        return get(dst, 0, dst.length);
    }

    public CharBuffer put(CharBuffer src) {
        if (src == this) throw new IllegalArgumentException("src == this");
        if (isReadOnly()) throw new ReadOnlyBufferException();
        int n = src.remaining();
        if (n > remaining()) throw new BufferOverflowException();
        for (int i = 0; i < n; i++) put(src.get());
        return this;
    }

    public CharBuffer put(char[] src, int offset, int length) {
        if (src == null) throw new NullPointerException("src");
        if (offset < 0 || length < 0 || offset > src.length - length) throw new IndexOutOfBoundsException();
        if (isReadOnly()) throw new ReadOnlyBufferException();
        if (length > remaining()) throw new BufferOverflowException();
        for (int i = 0; i < length; i++) put(src[offset + i]);
        return this;
    }

    public final CharBuffer put(char[] src) {
        return put(src, 0, src.length);
    }

    public final boolean hasArray() {
        return hb != null && !isReadOnly;
    }

    public final char[] array() {
        if (hb == null) throw new UnsupportedOperationException();
        if (isReadOnly) throw new ReadOnlyBufferException();
        return hb;
    }

    public final int arrayOffset() {
        if (hb == null) throw new UnsupportedOperationException();
        if (isReadOnly) throw new ReadOnlyBufferException();
        return offset;
    }

    public ByteOrder order() {
        return ByteOrder.nativeOrder();
    }

    public final int length() { return limit - position; }

    public final char charAt(int index) {
        if (index < 0 || index >= remaining()) throw new IndexOutOfBoundsException();
        return get(position + index);
    }

    public abstract CharBuffer subSequence(int start, int end);

    public CharBuffer append(CharSequence csq) { return put(csq == null ? "null" : csq.toString()); }

    public CharBuffer append(CharSequence csq, int start, int end) {
        return put((csq == null ? "null" : csq).subSequence(start, end).toString());
    }

    public CharBuffer append(char c) { return put(c); }

    public final CharBuffer put(String src) { return put(src, 0, src.length()); }

    public CharBuffer put(String src, int start, int end) {
        if (start < 0 || end < start || end > src.length()) throw new IndexOutOfBoundsException();
        if (isReadOnly()) throw new ReadOnlyBufferException();
        if (end - start > remaining()) throw new BufferOverflowException();
        for (int i = start; i < end; i++) put(src.charAt(i));
        return this;
    }

    public int read(CharBuffer target) throws IOException {
        if (target == this) throw new IllegalArgumentException("target == source");
        if (!hasRemaining()) return -1;
        int count = Math.min(remaining(), target.remaining());
        for (int i = 0; i < count; i++) {
            target.put(get());
        }
        return count;
    }

    public int compareTo(CharBuffer that) {
        int count = Math.min(remaining(), that.remaining());
        for (int i = 0; i < count; i++) {
            int difference = charAt(i) - that.charAt(i);
            if (difference != 0) return difference;
        }
        return remaining() - that.remaining();
    }

    @Override
    public boolean equals(Object ob) {
        if (this == ob) return true;
        if (!(ob instanceof CharBuffer)) return false;
        CharBuffer that = (CharBuffer) ob;
        int n = remaining();
        if (n != that.remaining()) return false;
        for (int i = 0; i < n; i++) {
            if (charAt(i) != that.charAt(i)) return false;
        }
        return true;
    }

    @Override
    public int hashCode() {
        int h = 1;
        int n = remaining();
        for (int i = 0; i < n; i++) {
            h = 31 * h + charAt(i);
        }
        return h;
    }

    @Override
    public boolean isReadOnly() { return isReadOnly; }

    @Override
    public boolean isDirect() { return false; }

    @Override
    public String toString() {
        int n = remaining();
        char[] chars = new char[n];
        for (int i = 0; i < n; i++) chars[i] = charAt(i);
        return new String(chars);
    }

    private static final class SequenceBuffer extends CharBuffer {
        private final CharSequence sequence;

        SequenceBuffer(CharSequence sequence, char[] array, int arrayOffset, int capacity,
                int pos, int lim, boolean readOnly) {
            super(0L, capacity, array, arrayOffset, readOnly);
            this.sequence = sequence;
            position(pos);
            limit(lim);
        }

        @Override
        public CharBuffer slice() {
            int rem = remaining();
            return new SequenceBuffer(sequence, hb, offset + position(), rem, 0, rem, isReadOnly);
        }

        @Override
        public CharBuffer duplicate() {
            SequenceBuffer copy = new SequenceBuffer(
                    sequence, hb, offset, capacity(), position(), limit(), isReadOnly);
            copy.mark = this.mark;
            return copy;
        }

        @Override
        public CharBuffer asReadOnlyBuffer() {
            SequenceBuffer copy = new SequenceBuffer(
                    sequence, hb, offset, capacity(), position(), limit(), true);
            copy.mark = this.mark;
            return copy;
        }

        @Override
        public char get() {
            if (!hasRemaining()) throw new BufferUnderflowException();
            int pos = position();
            char value = hb != null ? hb[offset + pos] : sequence.charAt(offset + pos);
            position(pos + 1);
            return value;
        }

        @Override
        public char get(int index) {
            if (index < 0 || index >= limit()) throw new IndexOutOfBoundsException();
            return hb != null ? hb[offset + index] : sequence.charAt(offset + index);
        }

        @Override
        public CharBuffer put(char value) {
            if (isReadOnly) throw new ReadOnlyBufferException();
            if (!hasRemaining()) throw new BufferOverflowException();
            int pos = position();
            hb[offset + pos] = value;
            position(pos + 1);
            return this;
        }

        @Override
        public CharBuffer put(int index, char value) {
            if (isReadOnly) throw new ReadOnlyBufferException();
            if (index < 0 || index >= limit()) throw new IndexOutOfBoundsException();
            hb[offset + index] = value;
            return this;
        }

        @Override
        public CharBuffer compact() {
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
        public CharBuffer subSequence(int start, int end) {
            if (start < 0 || end < start || end > remaining()) throw new IndexOutOfBoundsException();
            return new SequenceBuffer(
                    sequence, hb, offset, capacity(), position() + start, position() + end, isReadOnly);
        }
    }
}
