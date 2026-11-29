package java.util;

import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStreamReader;
import java.lang.reflect.Constructor;
import java.net.URL;

/**
 * Loads META-INF/services/ provider implementations for a service interface.
 */
public final class ServiceLoader<S> implements Iterable<S> {
    private static final String PREFIX = "META-INF/services/";

    private final Class<S> service;
    private final ClassLoader loader;
    private final List<S> providers = new ArrayList<S>();
    private List<String> pendingNames;
    private int pendingIndex;

    private ServiceLoader(Class<S> svc, ClassLoader cl) {
        if (svc == null) throw new NullPointerException("service == null");
        service = svc;
        loader = cl != null ? cl : ClassLoader.getSystemClassLoader();
        reload();
    }

    public void reload() {
        providers.clear();
        pendingNames = null;
        pendingIndex = 0;
    }

    private void ensureNamesLoaded() {
        if (pendingNames != null) return;
        pendingNames = new ArrayList<String>();
        Set<String> seen = new HashSet<String>();
        String resourceName = PREFIX + service.getName();
        collectFromLoader(loader, resourceName, seen);
        if (pendingNames.isEmpty() && loader != ClassLoader.getSystemClassLoader()) {
            collectFromLoader(ClassLoader.getSystemClassLoader(), resourceName, seen);
        }
    }

    private void collectFromLoader(ClassLoader cl, String resourceName, Set<String> seen) {
        if (cl == null) return;
        try {
            Enumeration<URL> urls = cl.getResources(resourceName);
            while (urls != null && urls.hasMoreElements()) {
                URL url = urls.nextElement();
                if (url != null) parseServiceFile(url, seen);
            }
        } catch (IOException ignored) {
        }
    }

    private void parseServiceFile(URL url, Set<String> seen) {
        BufferedReader reader = null;
        try {
            reader = new BufferedReader(new InputStreamReader(url.openStream(), "UTF-8"));
            String line;
            while ((line = reader.readLine()) != null) {
                int comment = line.indexOf('#');
                if (comment >= 0) line = line.substring(0, comment);
                String name = line.trim();
                if (!name.isEmpty() && seen.add(name)) {
                    pendingNames.add(name);
                }
            }
        } catch (IOException ignored) {
        } finally {
            if (reader != null) {
                try { reader.close(); } catch (IOException ignored) {}
            }
        }
    }

    private S instantiateNext() {
        ensureNamesLoaded();
        while (pendingIndex < pendingNames.size()) {
            String className = pendingNames.get(pendingIndex++);
            try {
                Class<?> c = Class.forName(className, false, loader);
                if (!service.isAssignableFrom(c)) continue;
                Constructor<?> ctor = c.getDeclaredConstructor();
                ctor.setAccessible(true);
                S instance = service.cast(ctor.newInstance());
                providers.add(instance);
                return instance;
            } catch (ClassNotFoundException ignored) {
            } catch (Throwable t) {
                throw new RuntimeException("Provider " + className + " could not be instantiated", t);
            }
        }
        return null;
    }

    @Override
    public Iterator<S> iterator() {
        return new Iterator<S>() {
            private int knownIndex = 0;

            @Override
            public boolean hasNext() {
                if (knownIndex < providers.size()) return true;
                return instantiateNext() != null;
            }

            @Override
            public S next() {
                if (!hasNext()) throw new NoSuchElementException();
                return providers.get(knownIndex++);
            }

            @Override
            public void remove() {
                throw new UnsupportedOperationException();
            }
        };
    }

    public static <S> ServiceLoader<S> load(Class<S> service) {
        return new ServiceLoader<S>(service, Thread.currentThread().getContextClassLoader());
    }

    public static <S> ServiceLoader<S> load(Class<S> service, ClassLoader loader) {
        return new ServiceLoader<S>(service, loader);
    }

    public static <S> ServiceLoader<S> loadInstalled(Class<S> service) {
        return new ServiceLoader<S>(service, ClassLoader.getSystemClassLoader());
    }
}
