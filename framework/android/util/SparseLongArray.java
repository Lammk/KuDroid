package android.util;

import java.util.Arrays;

/** Maps ints to longs with keys kept sorted, so index-based access follows key order. */
public class SparseLongArray implements Cloneable {
    private int[] mKeys;
    private long[] mValues;
    private int mSize;

    public SparseLongArray() {
        this(10);
    }

    public SparseLongArray(int initialCapacity) {
        mKeys = new int[Math.max(0, initialCapacity)];
        mValues = new long[mKeys.length];
    }

    @Override
    public SparseLongArray clone() {
        try {
            SparseLongArray clone = (SparseLongArray) super.clone();
            clone.mKeys = mKeys.clone();
            clone.mValues = mValues.clone();
            return clone;
        } catch (CloneNotSupportedException e) {
            throw new AssertionError(e);
        }
    }

    public long get(int key) {
        return get(key, 0L);
    }

    public long get(int key, long valueIfKeyNotFound) {
        int i = Arrays.binarySearch(mKeys, 0, mSize, key);
        return i < 0 ? valueIfKeyNotFound : mValues[i];
    }

    public void delete(int key) {
        int i = Arrays.binarySearch(mKeys, 0, mSize, key);
        if (i >= 0) removeAt(i);
    }

    public void removeAt(int index) {
        checkIndex(index);
        System.arraycopy(mKeys, index + 1, mKeys, index, mSize - (index + 1));
        System.arraycopy(mValues, index + 1, mValues, index, mSize - (index + 1));
        mSize--;
    }

    public void put(int key, long value) {
        int i = Arrays.binarySearch(mKeys, 0, mSize, key);
        if (i >= 0) {
            mValues[i] = value;
            return;
        }
        insert(~i, key, value);
    }

    private void insert(int index, int key, long value) {
        if (mSize == mKeys.length) {
            int capacity = mSize < 4 ? 8 : mSize * 2;
            mKeys = Arrays.copyOf(mKeys, capacity);
            mValues = Arrays.copyOf(mValues, capacity);
        }
        if (mSize - index > 0) {
            System.arraycopy(mKeys, index, mKeys, index + 1, mSize - index);
            System.arraycopy(mValues, index, mValues, index + 1, mSize - index);
        }
        mKeys[index] = key;
        mValues[index] = value;
        mSize++;
    }

    public int size() {
        return mSize;
    }

    public int keyAt(int index) {
        checkIndex(index);
        return mKeys[index];
    }

    public long valueAt(int index) {
        checkIndex(index);
        return mValues[index];
    }

    /** Index of |key|, or a negative number when absent. */
    public int indexOfKey(int key) {
        return Arrays.binarySearch(mKeys, 0, mSize, key);
    }

    public int indexOfValue(long value) {
        for (int i = 0; i < mSize; i++) {
            if (mValues[i] == value) return i;
        }
        return -1;
    }

    public void clear() {
        mSize = 0;
    }

    public void append(int key, long value) {
        if (mSize != 0 && key <= mKeys[mSize - 1]) {
            put(key, value);
            return;
        }
        insert(mSize, key, value);
    }

    private void checkIndex(int index) {
        if (index < 0 || index >= mSize) throw new ArrayIndexOutOfBoundsException(index);
    }

    @Override
    public String toString() {
        if (mSize <= 0) return "{}";
        StringBuilder buffer = new StringBuilder(mSize * 28);
        buffer.append('{');
        for (int i = 0; i < mSize; i++) {
            if (i > 0) buffer.append(", ");
            buffer.append(mKeys[i]).append('=').append(mValues[i]);
        }
        buffer.append('}');
        return buffer.toString();
    }
}
