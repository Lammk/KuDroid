package java.lang;

/** ThreadLocal that copies parent thread values to newly created child threads. */
public class InheritableThreadLocal<T> extends ThreadLocal<T> {

    public InheritableThreadLocal() {
    }

    protected T childValue(T parentValue) {
        return parentValue;
    }

    @SuppressWarnings("unchecked")
    Object childValueRaw(Object parentValue) {
        return childValue((T) parentValue);
    }

    @Override
    @SuppressWarnings("unchecked")
    public T get() {
        Thread t = Thread.currentThread();
        if (t != null) {
            java.util.IdentityHashMap<InheritableThreadLocal<?>, Object> map =
                    t.inheritableThreadLocals;
            if (map != null && map.containsKey(this)) {
                return (T) map.get(this);
            }
            T initial = initialValue();
            if (map == null) {
                map = new java.util.IdentityHashMap<InheritableThreadLocal<?>, Object>();
                t.inheritableThreadLocals = map;
            }
            map.put(this, initial);
            return initial;
        }
        return super.get();
    }

    @Override
    public void set(T value) {
        Thread t = Thread.currentThread();
        if (t != null) {
            java.util.IdentityHashMap<InheritableThreadLocal<?>, Object> map =
                    t.inheritableThreadLocals;
            if (map == null) {
                map = new java.util.IdentityHashMap<InheritableThreadLocal<?>, Object>();
                t.inheritableThreadLocals = map;
            }
            map.put(this, value);
            return;
        }
        super.set(value);
    }

    @Override
    public void remove() {
        Thread t = Thread.currentThread();
        if (t != null) {
            java.util.IdentityHashMap<InheritableThreadLocal<?>, Object> map =
                    t.inheritableThreadLocals;
            if (map != null) map.remove(this);
            return;
        }
        super.remove();
    }
}
