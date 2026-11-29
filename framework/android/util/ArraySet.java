package android.util;

import java.util.AbstractSet;
import java.util.ArrayList;
import java.util.Collection;
import java.util.Iterator;
import java.util.NoSuchElementException;
import java.util.Objects;
import java.util.Set;

/** Compact indexed set supporting O(1) positional lookup via valueAt/removeAt. */
public final class ArraySet<E> extends AbstractSet<E> implements Collection<E>, Set<E> {
    private final ArrayList<E> mItems;

    public ArraySet() {
        mItems = new ArrayList<E>();
    }

    public ArraySet(int capacity) {
        mItems = new ArrayList<E>(Math.max(0, capacity));
    }

    public ArraySet(ArraySet<E> set) {
        this(set != null ? set.size() : 0);
        if (set != null) addAll(set);
    }

    public ArraySet(Collection<? extends E> collection) {
        this(collection != null ? collection.size() : 0);
        if (collection != null) addAll(collection);
    }

    public void ensureCapacity(int minimumCapacity) {
        mItems.ensureCapacity(minimumCapacity);
    }

    @Override
    public void clear() {
        mItems.clear();
    }

    @Override
    public boolean contains(Object key) {
        return indexOf(key) >= 0;
    }

    public int indexOf(Object key) {
        int n = mItems.size();
        if (key == null) {
            for (int i = 0; i < n; i++) {
                if (mItems.get(i) == null) return i;
            }
        } else {
            for (int i = 0; i < n; i++) {
                if (key.equals(mItems.get(i))) return i;
            }
        }
        return -1;
    }

    public E valueAt(int index) {
        return mItems.get(index);
    }

    @Override
    public boolean isEmpty() {
        return mItems.isEmpty();
    }

    @Override
    public boolean add(E value) {
        if (indexOf(value) >= 0) return false;
        mItems.add(value);
        return true;
    }

    public void append(E value) {
        add(value);
    }

    public void addAll(ArraySet<? extends E> array) {
        if (array == null) return;
        int n = array.size();
        ensureCapacity(mItems.size() + n);
        for (int i = 0; i < n; i++) {
            add(array.valueAt(i));
        }
    }

    @Override
    public boolean remove(Object object) {
        int idx = indexOf(object);
        if (idx >= 0) {
            removeAt(idx);
            return true;
        }
        return false;
    }

    public E removeAt(int index) {
        return mItems.remove(index);
    }

    public boolean removeAll(ArraySet<? extends E> array) {
        if (array == null) return false;
        boolean changed = false;
        int n = array.size();
        for (int i = 0; i < n; i++) {
            changed |= remove(array.valueAt(i));
        }
        return changed;
    }

    @Override
    public int size() {
        return mItems.size();
    }

    @Override
    public Object[] toArray() {
        return mItems.toArray();
    }

    @Override
    public <T> T[] toArray(T[] array) {
        return mItems.toArray(array);
    }

    @Override
    public Iterator<E> iterator() {
        return new Iterator<E>() {
            private int mIndex = 0;
            private boolean mCanRemove = false;

            @Override
            public boolean hasNext() {
                return mIndex < mItems.size();
            }

            @Override
            public E next() {
                if (!hasNext()) throw new NoSuchElementException();
                mCanRemove = true;
                return mItems.get(mIndex++);
            }

            @Override
            public void remove() {
                if (!mCanRemove) throw new IllegalStateException();
                mItems.remove(--mIndex);
                mCanRemove = false;
            }
        };
    }

    @Override
    public int hashCode() {
        int h = 0;
        for (int i = 0, n = mItems.size(); i < n; i++) {
            h += Objects.hashCode(mItems.get(i));
        }
        return h;
    }
}
