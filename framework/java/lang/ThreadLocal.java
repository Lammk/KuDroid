package java.lang;

public class ThreadLocal<T> {

    private final java.util.HashMap<Thread, T> values = new java.util.HashMap<Thread, T>();

    public T get() {
        Thread t = Thread.currentThread();
        synchronized (values) {
            if (values.containsKey(t)) {
                return values.get(t);
            }
        }
        T initial = initialValue();
        synchronized (values) {
            values.put(t, initial);
        }
        return initial;
    }

    public void set(T value) {
        synchronized (values) {
            values.put(Thread.currentThread(), value);
        }
    }

    public void remove() {
        synchronized (values) {
            values.remove(Thread.currentThread());
        }
    }

    protected T initialValue() {
        return null;
    }

    public static <S> ThreadLocal<S> withInitial(
            final java.util.function.Supplier<? extends S> supplier) {
        if (supplier == null) throw new NullPointerException("supplier == null");
        return new ThreadLocal<S>() {
            @Override
            protected S initialValue() {
                return supplier.get();
            }
        };
    }
}
