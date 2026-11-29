package android.util;

import java.util.Arrays;

public class SparseBooleanArray implements Cloneable {
    private int[] mKeys;
    private boolean[] mValues;
    private int mSize;

    public SparseBooleanArray() {
        this(10);
    }

    public SparseBooleanArray(int initialCapacity) {
        if (initialCapacity <= 0) {
            mKeys = new int[0];
            mValues = new boolean[0];
        } else {
            mKeys = new int[initialCapacity];
            mValues = new boolean[initialCapacity];
        }
        mSize = 0;
    }

    @Override
    public SparseBooleanArray clone() {
        try {
            SparseBooleanArray clone = (SparseBooleanArray) super.clone();
            clone.mKeys = mKeys.clone();
            clone.mValues = mValues.clone();
            return clone;
        } catch (CloneNotSupportedException e) {
            throw new AssertionError(e);
        }
    }

    public boolean get(int key) {
        return get(key, false);
    }

    public boolean get(int key, boolean valueIfKeyNotFound) {
        int i = binarySearch(mKeys, mSize, key);
        return i < 0 ? valueIfKeyNotFound : mValues[i];
    }

    public void delete(int key) {
        int i = binarySearch(mKeys, mSize, key);
        if (i >= 0) {
            removeAt(i);
        }
    }

    public void removeAt(int index) {
        if (index < 0 || index >= mSize) throw new ArrayIndexOutOfBoundsException(index);
        System.arraycopy(mKeys, index + 1, mKeys, index, mSize - (index + 1));
        System.arraycopy(mValues, index + 1, mValues, index, mSize - (index + 1));
        mSize--;
    }

    public void put(int key, boolean value) {
        int i = binarySearch(mKeys, mSize, key);
        if (i >= 0) {
            mValues[i] = value;
            return;
        }
        i = ~i;
        ensureCapacity(mSize + 1);
        if (mSize - i > 0) {
            System.arraycopy(mKeys, i, mKeys, i + 1, mSize - i);
            System.arraycopy(mValues, i, mValues, i + 1, mSize - i);
        }
        mKeys[i] = key;
        mValues[i] = value;
        mSize++;
    }

    public int size() {
        return mSize;
    }

    public int keyAt(int index) {
        if (index < 0 || index >= mSize) throw new ArrayIndexOutOfBoundsException(index);
        return mKeys[index];
    }

    public boolean valueAt(int index) {
        if (index < 0 || index >= mSize) throw new ArrayIndexOutOfBoundsException(index);
        return mValues[index];
    }

    public void setValueAt(int index, boolean value) {
        if (index < 0 || index >= mSize) throw new ArrayIndexOutOfBoundsException(index);
        mValues[index] = value;
    }

    public void setKeyAt(int index, int key) {
        if (index < 0 || index >= mSize) throw new ArrayIndexOutOfBoundsException(index);
        mKeys[index] = key;
    }

    public int indexOfKey(int key) {
        return binarySearch(mKeys, mSize, key);
    }

    public int indexOfValue(boolean value) {
        for (int i = 0; i < mSize; i++) {
            if (mValues[i] == value) return i;
        }
        return -1;
    }

    public void clear() {
        mSize = 0;
    }

    public void append(int key, boolean value) {
        if (mSize != 0 && key <= mKeys[mSize - 1]) {
            put(key, value);
            return;
        }
        ensureCapacity(mSize + 1);
        mKeys[mSize] = key;
        mValues[mSize] = value;
        mSize++;
    }

    private void ensureCapacity(int minCapacity) {
        if (minCapacity <= mKeys.length) return;
        int newCap = Math.max(minCapacity, mKeys.length <= 4 ? 8 : mKeys.length * 2);
        mKeys = Arrays.copyOf(mKeys, newCap);
        mValues = Arrays.copyOf(mValues, newCap);
    }

    private static int binarySearch(int[] array, int size, int value) {
        int lo = 0;
        int hi = size - 1;
        while (lo <= hi) {
            int mid = (lo + hi) >>> 1;
            int midVal = array[mid];
            if (midVal < value) lo = mid + 1;
            else if (midVal > value) hi = mid - 1;
            else return mid;
        }
        return ~lo;
    }

    @Override
    public int hashCode() {
        int hashCode = mSize;
        for (int i = 0; i < mSize; i++) {
            hashCode = 31 * hashCode + mKeys[i] | (mValues[i] ? 1 : 0);
        }
        return hashCode;
    }

    @Override
    public boolean equals(Object that) {
        if (this == that) return true;
        if (!(that instanceof SparseBooleanArray)) return false;
        SparseBooleanArray other = (SparseBooleanArray) that;
        if (mSize != other.mSize) return false;
        for (int i = 0; i < mSize; i++) {
            if (mKeys[i] != other.mKeys[i] || mValues[i] != other.mValues[i]) return false;
        }
        return true;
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
