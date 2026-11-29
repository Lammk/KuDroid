package java.util;

/** HashMap maintaining doubly-linked insertion or access iteration order. */
public class LinkedHashMap<K, V> extends HashMap<K, V> {

    static final class LinkedNode<K, V> extends HashMap.Node<K, V> {
        LinkedNode<K, V> before;
        LinkedNode<K, V> after;

        LinkedNode(int hash, K key, V value) {
            super(hash, key, value);
        }
    }

    private transient LinkedNode<K, V> head;
    private transient LinkedNode<K, V> tail;
    private final boolean accessOrder;

    public LinkedHashMap() {
        super();
        this.accessOrder = false;
    }

    public LinkedHashMap(int initialCapacity) {
        super(initialCapacity);
        this.accessOrder = false;
    }

    public LinkedHashMap(int initialCapacity, float loadFactor) {
        super(initialCapacity, loadFactor);
        this.accessOrder = false;
    }

    public LinkedHashMap(int initialCapacity, float loadFactor, boolean accessOrder) {
        super(initialCapacity, loadFactor);
        this.accessOrder = accessOrder;
    }

    public LinkedHashMap(Map<? extends K, ? extends V> m) {
        super();
        this.accessOrder = false;
        putAll(m);
    }

    private void linkLast(LinkedNode<K, V> node) {
        LinkedNode<K, V> last = tail;
        tail = node;
        if (last == null) {
            head = node;
        } else {
            node.before = last;
            last.after = node;
        }
    }

    @Override
    HashMap.Node<K, V> newNode(int hash, K key, V value) {
        LinkedNode<K, V> node = new LinkedNode<K, V>(hash, key, value);
        linkLast(node);
        return node;
    }

    @Override
    void afterNodeAccess(HashMap.Node<K, V> e) {
        if (!accessOrder || !(e instanceof LinkedNode)) return;
        LinkedNode<K, V> node = (LinkedNode<K, V>) e;
        if (tail == node) return;
        LinkedNode<K, V> b = node.before;
        LinkedNode<K, V> a = node.after;
        node.after = null;
        if (b == null) head = a;
        else b.after = a;
        if (a != null) a.before = b;
        else tail = b;
        if (tail == null) {
            head = node;
            node.before = null;
        } else {
            node.before = tail;
            tail.after = node;
        }
        tail = node;
    }

    @Override
    void afterNodeInsertion(boolean evict) {
        LinkedNode<K, V> first = head;
        if (evict && first != null && removeEldestEntry(first)) {
            remove(first.key);
        }
    }

    @Override
    void afterNodeRemoval(HashMap.Node<K, V> e) {
        if (!(e instanceof LinkedNode)) return;
        LinkedNode<K, V> node = (LinkedNode<K, V>) e;
        LinkedNode<K, V> b = node.before;
        LinkedNode<K, V> a = node.after;
        node.before = null;
        node.after = null;
        if (b == null) head = a;
        else b.after = a;
        if (a == null) tail = b;
        else a.before = b;
    }

    protected boolean removeEldestEntry(Map.Entry<K, V> eldest) {
        return false;
    }

    public Map.Entry<K, V> eldest() {
        return head;
    }

    @Override
    public V get(Object key) {
        HashMap.Node<K, V> n = findNode(key);
        if (n == null) return null;
        if (accessOrder) afterNodeAccess(n);
        return n.value;
    }

    @Override
    public V getOrDefault(Object key, V defaultValue) {
        HashMap.Node<K, V> n = findNode(key);
        if (n == null) return defaultValue;
        if (accessOrder) afterNodeAccess(n);
        return n.value;
    }

    @Override
    public boolean containsValue(Object value) {
        for (LinkedNode<K, V> e = head; e != null; e = e.after) {
            if (value == null ? e.value == null : value.equals(e.value)) return true;
        }
        return false;
    }

    @Override
    public void clear() {
        super.clear();
        head = null;
        tail = null;
    }

    @Override
    public Set<K> keySet() {
        return new AbstractSet<K>() {
            public int size() { return LinkedHashMap.this.size(); }
            public boolean contains(Object o) { return LinkedHashMap.this.containsKey(o); }
            public boolean remove(Object o) {
                if (!LinkedHashMap.this.containsKey(o)) return false;
                LinkedHashMap.this.remove(o);
                return true;
            }
            public void clear() { LinkedHashMap.this.clear(); }
            public Iterator<K> iterator() {
                return new Iterator<K>() {
                    LinkedNode<K, V> next = head;
                    LinkedNode<K, V> current;
                    public boolean hasNext() { return next != null; }
                    public K next() {
                        if (next == null) throw new NoSuchElementException();
                        current = next;
                        next = next.after;
                        return current.key;
                    }
                    public void remove() {
                        if (current == null) throw new IllegalStateException();
                        LinkedHashMap.this.remove(current.key);
                        current = null;
                    }
                };
            }
        };
    }

    @Override
    public Collection<V> values() {
        return new AbstractCollection<V>() {
            public int size() { return LinkedHashMap.this.size(); }
            public boolean contains(Object o) { return LinkedHashMap.this.containsValue(o); }
            public void clear() { LinkedHashMap.this.clear(); }
            public Iterator<V> iterator() {
                return new Iterator<V>() {
                    LinkedNode<K, V> next = head;
                    LinkedNode<K, V> current;
                    public boolean hasNext() { return next != null; }
                    public V next() {
                        if (next == null) throw new NoSuchElementException();
                        current = next;
                        next = next.after;
                        return current.value;
                    }
                    public void remove() {
                        if (current == null) throw new IllegalStateException();
                        LinkedHashMap.this.remove(current.key);
                        current = null;
                    }
                };
            }
        };
    }

    @Override
    public Set<Entry<K, V>> entrySet() {
        return new AbstractSet<Entry<K, V>>() {
            public int size() { return LinkedHashMap.this.size(); }
            public void clear() { LinkedHashMap.this.clear(); }
            public boolean contains(Object o) {
                if (!(o instanceof Entry)) return false;
                Entry<?, ?> e = (Entry<?, ?>) o;
                HashMap.Node<K, V> node = findNode(e.getKey());
                return node != null && Objects.equals(node.value, e.getValue());
            }
            public boolean remove(Object o) {
                if (!(o instanceof Entry)) return false;
                Entry<?, ?> e = (Entry<?, ?>) o;
                return LinkedHashMap.this.remove(e.getKey(), e.getValue());
            }
            public Iterator<Entry<K, V>> iterator() {
                return new Iterator<Entry<K, V>>() {
                    LinkedNode<K, V> next = head;
                    LinkedNode<K, V> current;
                    public boolean hasNext() { return next != null; }
                    public Entry<K, V> next() {
                        if (next == null) throw new NoSuchElementException();
                        current = next;
                        next = next.after;
                        return current;
                    }
                    public void remove() {
                        if (current == null) throw new IllegalStateException();
                        LinkedHashMap.this.remove(current.key);
                        current = null;
                    }
                };
            }
        };
    }

    @Override
    public Object clone() {
        LinkedHashMap<K, V> copy = new LinkedHashMap<K, V>(Math.max(size(), 16), 0.75f, accessOrder);
        copy.putAll(this);
        return copy;
    }

    @Override
    public String toString() {
        StringBuilder sb = new StringBuilder("{");
        boolean first = true;
        for (LinkedNode<K, V> e = head; e != null; e = e.after) {
            if (!first) sb.append(", ");
            first = false;
            sb.append(e.key).append('=').append(e.value);
        }
        return sb.append('}').toString();
    }
}
