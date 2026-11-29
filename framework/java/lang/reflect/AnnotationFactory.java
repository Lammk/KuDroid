package java.lang.reflect;

import java.lang.annotation.Annotation;
import java.util.Arrays;

/**
 * Runtime proxy factory for DEX retention-runtime annotations.
 */
public final class AnnotationFactory {

    private AnnotationFactory() {}

    @SuppressWarnings("unchecked")
    public static <A extends Annotation> A create(
            final Class<A> annotationType,
            final String[] names,
            final Object[] values) {
        final String[] safeNames = names != null ? names : new String[0];
        final Object[] safeValues = values != null ? values : new Object[0];
        InvocationHandler handler = new AnnotationHandler(annotationType, safeNames, safeValues);
        return (A) Proxy.newProxyInstance(
                annotationType.getClassLoader(),
                new Class<?>[] { annotationType },
                handler);
    }

    private static final class AnnotationHandler implements InvocationHandler {
        private final Class<? extends Annotation> type;
        private final String[] names;
        private final Object[] values;

        AnnotationHandler(Class<? extends Annotation> type, String[] names, Object[] values) {
            this.type = type;
            this.names = names;
            this.values = values;
        }

        @Override
        public Object invoke(Object proxy, Method method, Object[] args) throws Throwable {
            String name = method.getName();
            int paramCount = method.getParameterCount();
            if (paramCount == 0) {
                if ("annotationType".equals(name)) {
                    return type;
                }
                if ("hashCode".equals(name)) {
                    return Integer.valueOf(computeHashCode());
                }
                if ("toString".equals(name)) {
                    return computeToString();
                }
                for (int i = 0; i < names.length; i++) {
                    if (name.equals(names[i])) {
                        return cloneArrayIfNeeded(values[i]);
                    }
                }
            } else if (paramCount == 1 && "equals".equals(name)) {
                return Boolean.valueOf(computeEquals(proxy, args != null && args.length > 0 ? args[0] : null));
            }
            return null;
        }

        private int computeHashCode() {
            int sum = 0;
            for (int i = 0; i < names.length && i < values.length; i++) {
                sum += (127 * names[i].hashCode()) ^ valueHash(values[i]);
            }
            return sum;
        }

        private boolean computeEquals(Object self, Object other) {
            if (other == self) return true;
            if (!type.isInstance(other)) return false;
            Method[] methods = type.getDeclaredMethods();
            for (int i = 0; i < methods.length; i++) {
                Method m = methods[i];
                if (m.isSynthetic() || m.getParameterCount() != 0) continue;
                Object mine = findValue(m.getName());
                try {
                    Object theirs = m.invoke(other);
                    if (!valueEquals(mine, theirs)) return false;
                } catch (Throwable t) {
                    return false;
                }
            }
            return true;
        }

        private Object findValue(String memberName) {
            for (int i = 0; i < names.length && i < values.length; i++) {
                if (memberName.equals(names[i])) {
                    return values[i];
                }
            }
            return null;
        }

        private String computeToString() {
            StringBuilder sb = new StringBuilder();
            sb.append('@').append(type.getName()).append('(');
            for (int i = 0; i < names.length && i < values.length; i++) {
                if (i > 0) sb.append(", ");
                sb.append(names[i]).append('=').append(valueToString(values[i]));
            }
            sb.append(')');
            return sb.toString();
        }
    }

    private static Object cloneArrayIfNeeded(Object value) {
        if (value == null || !value.getClass().isArray()) {
            return value;
        }
        if (value instanceof boolean[]) return ((boolean[]) value).clone();
        if (value instanceof byte[]) return ((byte[]) value).clone();
        if (value instanceof short[]) return ((short[]) value).clone();
        if (value instanceof char[]) return ((char[]) value).clone();
        if (value instanceof int[]) return ((int[]) value).clone();
        if (value instanceof long[]) return ((long[]) value).clone();
        if (value instanceof float[]) return ((float[]) value).clone();
        if (value instanceof double[]) return ((double[]) value).clone();
        return ((Object[]) value).clone();
    }

    private static int valueHash(Object value) {
        if (value == null) return 0;
        if (!value.getClass().isArray()) return value.hashCode();
        if (value instanceof boolean[]) return Arrays.hashCode((boolean[]) value);
        if (value instanceof byte[]) return Arrays.hashCode((byte[]) value);
        if (value instanceof short[]) return Arrays.hashCode((short[]) value);
        if (value instanceof char[]) return Arrays.hashCode((char[]) value);
        if (value instanceof int[]) return Arrays.hashCode((int[]) value);
        if (value instanceof long[]) return Arrays.hashCode((long[]) value);
        if (value instanceof float[]) return Arrays.hashCode((float[]) value);
        if (value instanceof double[]) return Arrays.hashCode((double[]) value);
        return Arrays.hashCode((Object[]) value);
    }

    private static boolean valueEquals(Object a, Object b) {
        if (a == b) return true;
        if (a == null || b == null) return false;
        if (!a.getClass().isArray()) return a.equals(b);
        if (a instanceof boolean[] && b instanceof boolean[]) {
            return Arrays.equals((boolean[]) a, (boolean[]) b);
        }
        if (a instanceof byte[] && b instanceof byte[]) {
            return Arrays.equals((byte[]) a, (byte[]) b);
        }
        if (a instanceof short[] && b instanceof short[]) {
            return Arrays.equals((short[]) a, (short[]) b);
        }
        if (a instanceof char[] && b instanceof char[]) {
            return Arrays.equals((char[]) a, (char[]) b);
        }
        if (a instanceof int[] && b instanceof int[]) {
            return Arrays.equals((int[]) a, (int[]) b);
        }
        if (a instanceof long[] && b instanceof long[]) {
            return Arrays.equals((long[]) a, (long[]) b);
        }
        if (a instanceof float[] && b instanceof float[]) {
            return Arrays.equals((float[]) a, (float[]) b);
        }
        if (a instanceof double[] && b instanceof double[]) {
            return Arrays.equals((double[]) a, (double[]) b);
        }
        if (a instanceof Object[] && b instanceof Object[]) {
            return Arrays.equals((Object[]) a, (Object[]) b);
        }
        return false;
    }

    private static String valueToString(Object value) {
        if (value == null) return "null";
        if (!value.getClass().isArray()) return String.valueOf(value);
        if (value instanceof boolean[]) return Arrays.toString((boolean[]) value);
        if (value instanceof byte[]) return Arrays.toString((byte[]) value);
        if (value instanceof short[]) return Arrays.toString((short[]) value);
        if (value instanceof char[]) return Arrays.toString((char[]) value);
        if (value instanceof int[]) return Arrays.toString((int[]) value);
        if (value instanceof long[]) return Arrays.toString((long[]) value);
        if (value instanceof float[]) return Arrays.toString((float[]) value);
        if (value instanceof double[]) return Arrays.toString((double[]) value);
        return Arrays.toString((Object[]) value);
    }
}
