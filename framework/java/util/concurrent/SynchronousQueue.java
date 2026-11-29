package java.util.concurrent;

import java.util.AbstractQueue;
import java.util.Collection;
import java.util.Iterator;
import java.util.Collections;
import java.io.Serializable;

public class SynchronousQueue<E> extends AbstractQueue<E> implements BlockingQueue<E>, Serializable {
    private static final long serialVersionUID = -3223113410248163686L;

    private final boolean fair;
    private transient Waiter<E> producers;
    private transient Waiter<E> consumers;

    private static final class Waiter<E> {
        E value;
        boolean matched;
        Waiter<E> next;
        Waiter(E value) { this.value = value; }
    }

    public SynchronousQueue() { this(false); }
    public SynchronousQueue(boolean fair) { this.fair = fair; }

    // Transfers complete only when an opposite waiter accepts them.
    private E match(E value, boolean producer) {
        Waiter<E> other = producer ? consumers : producers;
        if (other == null) return null;
        if (producer) consumers = other.next;
        else producers = other.next;
        other.next = null;
        if (producer) other.value = value;
        other.matched = true;
        notifyAll();
        return other.value;
    }

    private void enqueue(Waiter<E> waiter, boolean producer) {
        Waiter<E> head = producer ? producers : consumers;
        if (fair && head != null) {
            Waiter<E> tail = head;
            while (tail.next != null) tail = tail.next;
            tail.next = waiter;
        } else {
            waiter.next = head;
            head = waiter;
        }
        if (producer) producers = head;
        else consumers = head;
    }

    private void removeWaiter(Waiter<E> waiter, boolean producer) {
        Waiter<E> head = producer ? producers : consumers;
        if (head == waiter) head = waiter.next;
        else {
            Waiter<E> previous = head;
            while (previous != null && previous.next != waiter) previous = previous.next;
            if (previous != null) previous.next = waiter.next;
        }
        if (producer) producers = head;
        else consumers = head;
        waiter.next = null;
        waiter.value = null;
    }

    private synchronized E transfer(E value, boolean producer, boolean timed, long nanos)
            throws InterruptedException {
        if (Thread.interrupted()) throw new InterruptedException();
        E accepted = match(value, producer);
        if (accepted != null) return accepted;
        if (timed && nanos <= 0) return null;
        Waiter<E> waiter = new Waiter<E>(value);
        enqueue(waiter, producer);
        long start = timed ? System.nanoTime() : 0;
        try {
            while (!waiter.matched) {
                if (timed) {
                    long elapsed = System.nanoTime() - start;
                    if (elapsed >= nanos) return null;
                    // Bound each wait so saturated timeouts cannot overflow the host clock.
                    long remaining = Math.min(nanos - elapsed, 86400000000000L);
                    wait(remaining / 1000000L, (int) (remaining % 1000000L));
                } else wait();
            }
            return waiter.value;
        } catch (InterruptedException interrupted) {
            if (!waiter.matched) throw interrupted;
            Thread.currentThread().interrupt();
            return waiter.value;
        } finally {
            if (!waiter.matched) removeWaiter(waiter, producer);
        }
    }

    public void put(E e) throws InterruptedException {
        if (e == null) throw new NullPointerException();
        transfer(e, true, false, 0);
    }

    public boolean offer(E e, long timeout, TimeUnit unit) throws InterruptedException {
        if (e == null) throw new NullPointerException();
        return transfer(e, true, true, unit.toNanos(timeout)) != null;
    }

    public synchronized boolean offer(E e) {
        if (e == null) throw new NullPointerException();
        return match(e, true) != null;
    }

    public E take() throws InterruptedException { return transfer(null, false, false, 0); }

    public E poll(long timeout, TimeUnit unit) throws InterruptedException {
        return transfer(null, false, true, unit.toNanos(timeout));
    }

    public synchronized E poll() { return match(null, false); }

    public boolean isEmpty() {
        return true;
    }

    public int size() {
        return 0;
    }

    public int remainingCapacity() {
        return 0;
    }

    public void clear() {}

    public boolean contains(Object o) {
        return false;
    }

    public boolean remove(Object o) {
        return false;
    }

    public boolean containsAll(Collection<?> c) {
        return c.isEmpty();
    }

    public boolean removeAll(Collection<?> c) {
        if (c == null) throw new NullPointerException();
        return false;
    }

    public boolean retainAll(Collection<?> c) {
        if (c == null) throw new NullPointerException();
        return false;
    }

    public E peek() {
        return null;
    }

    public Iterator<E> iterator() {
        return Collections.<E>emptyList().iterator();
    }

    public Object[] toArray() {
        return new Object[0];
    }

    public <T> T[] toArray(T[] a) {
        if (a.length > 0)
            a[0] = null;
        return a;
    }

    public int drainTo(Collection<? super E> c) {
        return drainTo(c, Integer.MAX_VALUE);
    }

    public int drainTo(Collection<? super E> c, int maxElements) {
        if (c == null) throw new NullPointerException();
        if (c == this) throw new IllegalArgumentException();
        int count = 0;
        E value;
        while (count < maxElements && (value = poll()) != null) {
            c.add(value);
            count++;
        }
        return count;
    }
}
