package java.util.concurrent;

public class ConcurrentHashMap<K, V> extends java.util.HashMap<K, V> {

    public ConcurrentHashMap() {
    }

    public ConcurrentHashMap(int initialCapacity) {
        super(initialCapacity);
    }

    public ConcurrentHashMap(int initialCapacity, float loadFactor, int concurrencyLevel) {
        super(checkedCapacity(initialCapacity, loadFactor, concurrencyLevel), loadFactor);
    }

    private static int checkedCapacity(int initialCapacity, float loadFactor, int concurrencyLevel) {
        if (initialCapacity < 0 || !(loadFactor > 0.0f) || concurrencyLevel <= 0) {
            throw new IllegalArgumentException();
        }
        // Prevent overflow while the backing table rounds up to a power of two.
        if (initialCapacity > (1 << 30)) {
            throw new OutOfMemoryError("Required array size too large");
        }
        return initialCapacity;
    }

    public ConcurrentHashMap(java.util.Map<? extends K, ? extends V> m) {
        super(m);
    }

    public synchronized V get(Object key) {
        return super.get(key);
    }

    public synchronized V put(K key, V value) {
        return super.put(key, value);
    }

    public synchronized V putIfAbsent(K key, V value) {
        return super.putIfAbsent(key, value);
    }

    public synchronized V remove(Object key) {
        return super.remove(key);
    }

    public synchronized boolean containsKey(Object key) {
        return super.containsKey(key);
    }

    public synchronized int size() {
        return super.size();
    }

    public synchronized void clear() {
        super.clear();
    }

    public synchronized V getOrDefault(Object key, V defaultValue) {
        return super.getOrDefault(key, defaultValue);
    }

    public synchronized boolean remove(Object key, Object value) {
        return super.remove(key, value);
    }

    public synchronized boolean replace(K key, V oldValue, V newValue) {
        return super.replace(key, oldValue, newValue);
    }

    public synchronized V replace(K key, V value) {
        return super.replace(key, value);
    }

    public synchronized V computeIfAbsent(K key,
            java.util.function.Function<? super K, ? extends V> mappingFunction) {
        return super.computeIfAbsent(key, mappingFunction);
    }

    public synchronized V computeIfPresent(K key,
            java.util.function.BiFunction<? super K, ? super V, ? extends V> remappingFunction) {
        return super.computeIfPresent(key, remappingFunction);
    }

    public synchronized V compute(K key,
            java.util.function.BiFunction<? super K, ? super V, ? extends V> remappingFunction) {
        return super.compute(key, remappingFunction);
    }

    public synchronized V merge(K key, V value,
            java.util.function.BiFunction<? super V, ? super V, ? extends V> remappingFunction) {
        return super.merge(key, value, remappingFunction);
    }

    public synchronized void forEach(
            java.util.function.BiConsumer<? super K, ? super V> action) {
        super.forEach(action);
    }

    public static <K> KeySetView<K, Boolean> newKeySet() {
        return new KeySetView<K, Boolean>(new ConcurrentHashMap<K, Boolean>(), Boolean.TRUE);
    }

    public static <K> KeySetView<K, Boolean> newKeySet(int initialCapacity) {
        return new KeySetView<K, Boolean>(
                new ConcurrentHashMap<K, Boolean>(initialCapacity), Boolean.TRUE);
    }

    public static class KeySetView<K, V> extends java.util.AbstractSet<K>
            implements java.util.Set<K>, java.io.Serializable {
        private final ConcurrentHashMap<K, V> map;
        private final V value;

        KeySetView(ConcurrentHashMap<K, V> map, V value) {
            this.map = map;
            this.value = value;
        }

        public ConcurrentHashMap<K, V> getMap() { return map; }
        public V getMappedValue() { return value; }
        public int size() { return map.size(); }
        public boolean contains(Object o) { return map.containsKey(o); }
        public boolean remove(Object o) { return map.remove(o) != null; }
        public void clear() { map.clear(); }

        public boolean add(K e) {
            if (value == null) throw new UnsupportedOperationException();
            return map.putIfAbsent(e, value) == null;
        }

        public java.util.Iterator<K> iterator() {
            return map.keySet().iterator();
        }
    }
}
