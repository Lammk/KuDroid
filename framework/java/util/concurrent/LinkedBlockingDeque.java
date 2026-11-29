package java.util.concurrent;

import java.io.Serializable;
import java.util.AbstractQueue;
import java.util.ArrayList;
import java.util.Collection;
import java.util.Iterator;
import java.util.NoSuchElementException;

public class LinkedBlockingDeque<E> extends AbstractQueue<E> implements BlockingDeque<E>, Serializable {
    private static final long serialVersionUID = -387911632671998426L;

    private Object[] elements;
    private int head;
    private int count;
    private final int capacity;

    public LinkedBlockingDeque() {
        this(Integer.MAX_VALUE);
    }

    public LinkedBlockingDeque(int capacity) {
        if (capacity <= 0) throw new IllegalArgumentException();
        this.capacity = capacity;
        int init = 16;
        if (capacity < init) {
            init = Integer.highestOneBit(capacity);
            if (init < capacity) init <<= 1;
            if (init < 2) init = 2;
        }
        this.elements = new Object[init];
    }

    public LinkedBlockingDeque(Collection<? extends E> c) {
        this(Integer.MAX_VALUE);
        addAll(c);
    }

    private void grow() {
        int oldLen = elements.length;
        if (oldLen >= (1 << 30)) throw new OutOfMemoryError("Deque array limit");
        int newLen = oldLen << 1;
        Object[] next = new Object[newLen];
        int right = oldLen - head;
        System.arraycopy(elements, head, next, 0, right);
        System.arraycopy(elements, 0, next, right, head);
        elements = next;
        head = 0;
    }

    private void linkFirst(E e) {
        if (count == elements.length) grow();
        head = (head - 1) & (elements.length - 1);
        elements[head] = e;
        count++;
    }

    private void linkLast(E e) {
        if (count == elements.length) grow();
        elements[(head + count) & (elements.length - 1)] = e;
        count++;
    }

    @SuppressWarnings("unchecked")
    private E unlinkFirst() {
        E x = (E) elements[head];
        elements[head] = null;
        head = (head + 1) & (elements.length - 1);
        count--;
        return x;
    }

    @SuppressWarnings("unchecked")
    private E unlinkLast() {
        int last = (head + count - 1) & (elements.length - 1);
        E x = (E) elements[last];
        elements[last] = null;
        count--;
        return x;
    }

    private void unlinkAt(int logicalIndex) {
        int mask = elements.length - 1;
        for (int i = logicalIndex; i < count - 1; i++) {
            elements[(head + i) & mask] = elements[(head + i + 1) & mask];
        }
        elements[(head + count - 1) & mask] = null;
        count--;
    }

    @Override
    public synchronized void addFirst(E e) {
        if (!offerFirst(e)) throw new IllegalStateException("Deque full");
    }

    @Override
    public synchronized void addLast(E e) {
        if (!offerLast(e)) throw new IllegalStateException("Deque full");
    }

    @Override
    public synchronized boolean offerFirst(E e) {
        if (e == null) throw new NullPointerException();
        if (count >= capacity) return false;
        linkFirst(e);
        notifyAll();
        return true;
    }

    @Override
    public synchronized boolean offerLast(E e) {
        if (e == null) throw new NullPointerException();
        if (count >= capacity) return false;
        linkLast(e);
        notifyAll();
        return true;
    }

    @Override
    public synchronized void putFirst(E e) throws InterruptedException {
        if (e == null) throw new NullPointerException();
        if (Thread.interrupted()) throw new InterruptedException();
        while (count >= capacity) wait();
        linkFirst(e);
        notifyAll();
    }

    @Override
    public synchronized void putLast(E e) throws InterruptedException {
        if (e == null) throw new NullPointerException();
        if (Thread.interrupted()) throw new InterruptedException();
        while (count >= capacity) wait();
        linkLast(e);
        notifyAll();
    }

    @Override
    public synchronized boolean offerFirst(E e, long timeout, TimeUnit unit) throws InterruptedException {
        if (e == null) throw new NullPointerException();
        long nanos = unit.toNanos(timeout);
        long start = System.nanoTime();
        if (Thread.interrupted()) throw new InterruptedException();
        while (count >= capacity) {
            long rem = nanos <= 0 ? 0 : nanos - (System.nanoTime() - start);
            if (rem <= 0) return false;
            wait(rem / 1000000L, (int) (rem % 1000000L));
        }
        linkFirst(e);
        notifyAll();
        return true;
    }

    @Override
    public synchronized boolean offerLast(E e, long timeout, TimeUnit unit) throws InterruptedException {
        if (e == null) throw new NullPointerException();
        long nanos = unit.toNanos(timeout);
        long start = System.nanoTime();
        if (Thread.interrupted()) throw new InterruptedException();
        while (count >= capacity) {
            long rem = nanos <= 0 ? 0 : nanos - (System.nanoTime() - start);
            if (rem <= 0) return false;
            wait(rem / 1000000L, (int) (rem % 1000000L));
        }
        linkLast(e);
        notifyAll();
        return true;
    }

    @Override
    public synchronized E removeFirst() {
        E x = pollFirst();
        if (x == null) throw new NoSuchElementException();
        return x;
    }

    @Override
    public synchronized E removeLast() {
        E x = pollLast();
        if (x == null) throw new NoSuchElementException();
        return x;
    }

    @Override
    public synchronized E pollFirst() {
        if (count == 0) return null;
        E x = unlinkFirst();
        notifyAll();
        return x;
    }

    @Override
    public synchronized E pollLast() {
        if (count == 0) return null;
        E x = unlinkLast();
        notifyAll();
        return x;
    }

    @Override
    public synchronized E takeFirst() throws InterruptedException {
        if (Thread.interrupted()) throw new InterruptedException();
        while (count == 0) wait();
        E x = unlinkFirst();
        notifyAll();
        return x;
    }

    @Override
    public synchronized E takeLast() throws InterruptedException {
        if (Thread.interrupted()) throw new InterruptedException();
        while (count == 0) wait();
        E x = unlinkLast();
        notifyAll();
        return x;
    }

    @Override
    public synchronized E pollFirst(long timeout, TimeUnit unit) throws InterruptedException {
        long nanos = unit.toNanos(timeout);
        long start = System.nanoTime();
        if (Thread.interrupted()) throw new InterruptedException();
        while (count == 0) {
            long rem = nanos <= 0 ? 0 : nanos - (System.nanoTime() - start);
            if (rem <= 0) return null;
            wait(rem / 1000000L, (int) (rem % 1000000L));
        }
        E x = unlinkFirst();
        notifyAll();
        return x;
    }

    @Override
    public synchronized E pollLast(long timeout, TimeUnit unit) throws InterruptedException {
        long nanos = unit.toNanos(timeout);
        long start = System.nanoTime();
        if (Thread.interrupted()) throw new InterruptedException();
        while (count == 0) {
            long rem = nanos <= 0 ? 0 : nanos - (System.nanoTime() - start);
            if (rem <= 0) return null;
            wait(rem / 1000000L, (int) (rem % 1000000L));
        }
        E x = unlinkLast();
        notifyAll();
        return x;
    }

    @Override
    @SuppressWarnings("unchecked")
    public synchronized E getFirst() {
        if (count == 0) throw new NoSuchElementException();
        return (E) elements[head];
    }

    @Override
    @SuppressWarnings("unchecked")
    public synchronized E getLast() {
        if (count == 0) throw new NoSuchElementException();
        return (E) elements[(head + count - 1) & (elements.length - 1)];
    }

    @Override
    @SuppressWarnings("unchecked")
    public synchronized E peekFirst() {
        return count == 0 ? null : (E) elements[head];
    }

    @Override
    @SuppressWarnings("unchecked")
    public synchronized E peekLast() {
        return count == 0 ? null : (E) elements[(head + count - 1) & (elements.length - 1)];
    }

    @Override
    public synchronized boolean removeFirstOccurrence(Object o) {
        if (o == null) return false;
        int mask = elements.length - 1;
        for (int i = 0; i < count; i++) {
            if (o.equals(elements[(head + i) & mask])) {
                unlinkAt(i);
                notifyAll();
                return true;
            }
        }
        return false;
    }

    @Override
    public synchronized boolean removeLastOccurrence(Object o) {
        if (o == null) return false;
        int mask = elements.length - 1;
        for (int i = count - 1; i >= 0; i--) {
            if (o.equals(elements[(head + i) & mask])) {
                unlinkAt(i);
                notifyAll();
                return true;
            }
        }
        return false;
    }

    @Override
    public boolean offer(E e) {
        return offerLast(e);
    }

    @Override
    public void put(E e) throws InterruptedException {
        putLast(e);
    }

    @Override
    public boolean offer(E e, long timeout, TimeUnit unit) throws InterruptedException {
        return offerLast(e, timeout, unit);
    }

    @Override
    public E poll() {
        return pollFirst();
    }

    @Override
    public E take() throws InterruptedException {
        return takeFirst();
    }

    @Override
    public E poll(long timeout, TimeUnit unit) throws InterruptedException {
        return pollFirst(timeout, unit);
    }

    @Override
    public E peek() {
        return peekFirst();
    }

    @Override
    public void push(E e) {
        addFirst(e);
    }

    @Override
    public E pop() {
        return removeFirst();
    }

    @Override
    public synchronized int remainingCapacity() {
        return capacity - count;
    }

    @Override
    public synchronized int drainTo(Collection<? super E> c) {
        return drainTo(c, Integer.MAX_VALUE);
    }

    public synchronized int drainTo(Collection<? super E> c, int maxElements) {
        if (c == null) throw new NullPointerException();
        if (c == this) throw new IllegalArgumentException();
        if (maxElements <= 0) return 0;
        int n = Math.min(maxElements, count);
        for (int i = 0; i < n; ++i) {
            c.add(unlinkFirst());
        }
        if (n > 0) notifyAll();
        return n;
    }

    @Override
    public synchronized int size() {
        return count;
    }

    @Override
    public synchronized boolean contains(Object o) {
        if (o == null) return false;
        int mask = elements.length - 1;
        for (int i = 0; i < count; i++) {
            if (o.equals(elements[(head + i) & mask])) return true;
        }
        return false;
    }

    @Override
    public synchronized void clear() {
        int mask = elements.length - 1;
        for (int i = 0; i < count; i++) {
            elements[(head + i) & mask] = null;
        }
        head = 0;
        count = 0;
        notifyAll();
    }

    @Override
    @SuppressWarnings("unchecked")
    public synchronized Iterator<E> iterator() {
        ArrayList<E> snap = new ArrayList<E>(count);
        int mask = elements.length - 1;
        for (int i = 0; i < count; i++) {
            snap.add((E) elements[(head + i) & mask]);
        }
        return snap.iterator();
    }

    @Override
    @SuppressWarnings("unchecked")
    public synchronized Iterator<E> descendingIterator() {
        ArrayList<E> rev = new ArrayList<E>(count);
        int mask = elements.length - 1;
        for (int i = count - 1; i >= 0; --i) {
            rev.add((E) elements[(head + i) & mask]);
        }
        return rev.iterator();
    }
}
