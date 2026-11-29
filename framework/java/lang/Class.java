package java.lang;

/** Expose class metadata through native reflection. */



public final class Class<T> implements java.lang.reflect.Type, java.lang.reflect.GenericDeclaration {

    private Class() {
    }

    public boolean desiredAssertionStatus() {
        return false;
    }

    public native String getName();

    public native Class<? super T> getSuperclass();

    public native Class<?>[] getInterfaces();

    public native boolean isInterface();

    public native boolean isArray();

    public native boolean isPrimitive();

    public native boolean isEnum();

    public native int getModifiers();

    public native Class<?> getComponentType();

    public native boolean isInstance(Object obj);

    public native boolean isAssignableFrom(Class<?> other);

    /** This class cast to a subclass of `clazz`, or ClassCastException. */
    @SuppressWarnings("unchecked")
    public <U> Class<? extends U> asSubclass(Class<U> clazz) {
        if (clazz.isAssignableFrom(this)) return (Class<? extends U>) this;
        throw new ClassCastException(this.toString());
    }

    public native T newInstance() throws InstantiationException, IllegalAccessException;

    public native ClassLoader getClassLoader();

    public native java.lang.reflect.Method[] getDeclaredMethods();

    public native java.lang.reflect.Field[] getDeclaredFields();

    public native java.lang.reflect.Constructor<T>[] getDeclaredConstructors();

    public static native Class<?> forName(String className) throws ClassNotFoundException;

    public static native Class<?> forName(String className, boolean initialize, ClassLoader loader)
            throws ClassNotFoundException;

    /**
     * The Class object for a primitive type, named the way Java source names it
     * ("int", "void", ...).
     *
     * Not an API apps call directly. It exists because javac compiles every primitive
     * class literal into a read of the matching box class's TYPE field — {@code int.class}
     * is {@code getstatic java/lang/Integer.TYPE}, {@code void.class} is
     * {@code getstatic java/lang/Void.TYPE} — so this one method backs all nine primitive
     * literals appearing in guest bytecode.
     *
     * Those TYPE fields used to be initialised to null, and the damage was much wider than
     * a null literal. getMethod, getDeclaredConstructor and getDeclaredMethod all compare
     * parameter types by reference identity: one side came from the DEX signature and was a
     * real Class for descriptor "I", the other was the app's {@code int.class} and was
     * null. They never matched, so EVERY reflective lookup whose signature mentioned a
     * primitive failed with NoSuchMethodException — for any app, with nothing in the
     * message pointing at the literal that was actually empty.
     */
    static native Class<?> getPrimitiveClass(String name);

    public String getSimpleName() {
        String name = getName();
        int dollar = name.lastIndexOf('$');
        if (dollar >= 0) {
            return name.substring(dollar + 1);
        }
        int dot = name.lastIndexOf('.');
        return dot >= 0 ? name.substring(dot + 1) : name;
    }

    public String getCanonicalName() {
        return getName().replace('$', '.');
    }

    /** Source-style type name: "int" for primitives, "java.lang.String[]" for arrays, getName otherwise. */








    public String getTypeName() {
        if (isArray()) {
            return getComponentType().getTypeName() + "[]";
        }
        String name = getName();
        if (name.length() == 1) {
            char c = name.charAt(0);
            if (c == 'Z') return "boolean";
            if (c == 'B') return "byte";
            if (c == 'C') return "char";
            if (c == 'S') return "short";
            if (c == 'I') return "int";
            if (c == 'J') return "long";
            if (c == 'F') return "float";
            if (c == 'D') return "double";
            if (c == 'V') return "void";
        }
        return name;
    }

    public String getPackageName() {
        String name = getName();
        int dot = name.lastIndexOf('.');
        return dot >= 0 ? name.substring(0, dot) : "";
    }

    /**
     * The package this class belongs to.
     *
     * Was auto-stubbed to null because java.lang.Package did not exist, and the
     * common idiom getClass().getPackage().getImplementationVersion() then threw a
     * NullPointerException. Returns null only for a class in the default package,
     * which is what the JVM does and what callers check for.
     */
    public Package getPackage() {
        String pkg = getPackageName();
        if (pkg == null || pkg.isEmpty()) return null;
        return new Package(pkg);
    }

    public native boolean isAnnotation();

    public native boolean isSynthetic();

    public T cast(Object obj) {
        if (obj != null && !isInstance(obj)) {
            throw new ClassCastException(obj.getClass().getName() + " not " + getName());
        }
        return (T) obj;
    }

    public java.lang.reflect.Method getDeclaredMethod(String name, Class<?>... parameterTypes)
            throws NoSuchMethodException {
        java.lang.reflect.Method[] all = getDeclaredMethods();
        for (int i = 0; i < all.length; i++) {
            if (all[i].getName().equals(name) && matches(all[i].getParameterTypes(), parameterTypes)) {
                return all[i];
            }
        }
        throw new NoSuchMethodException(getName() + "." + name);
    }

    /** A public method by name and parameter types, from this class OR any interface it implements. */














    public java.lang.reflect.Method getMethod(String name, Class<?>... parameterTypes)
            throws NoSuchMethodException {
        Class<?> c = this;
        while (c != null) {
            java.lang.reflect.Method[] all = c.getDeclaredMethods();
            for (int i = 0; i < all.length; i++) {
                if (all[i].getName().equals(name)
                        && matches(all[i].getParameterTypes(), parameterTypes)) {
                    return all[i];
                }
            }
            c = c.getSuperclass();
        }
        // Interfaces, walked transitively: a method may be declared on an interface
        // the directly-implemented one extends.
        java.lang.reflect.Method found = findInterfaceMethod(this, name, parameterTypes);
        if (found != null) return found;
        throw new NoSuchMethodException(getName() + "." + name);
    }

    /** Depth-first search of the interface graph reachable from `c`, or null. */
    private static java.lang.reflect.Method findInterfaceMethod(
            Class<?> c, String name, Class<?>[] parameterTypes) {
        while (c != null) {
            Class<?>[] ifaces = c.getInterfaces();
            for (int i = 0; i < ifaces.length; i++) {
                if (ifaces[i] == null) continue;
                java.lang.reflect.Method[] all = ifaces[i].getDeclaredMethods();
                for (int j = 0; j < all.length; j++) {
                    if (all[j].getName().equals(name)
                            && matches(all[j].getParameterTypes(), parameterTypes)) {
                        return all[j];
                    }
                }
                java.lang.reflect.Method deeper =
                        findInterfaceMethod(ifaces[i], name, parameterTypes);
                if (deeper != null) return deeper;
            }
            c = c.getSuperclass();
        }
        return null;
    }

    /** Every public method of this class, its superclasses AND its interfaces. */






    public java.lang.reflect.Method[] getMethods() {
        java.util.ArrayList<java.lang.reflect.Method> out =
                new java.util.ArrayList<java.lang.reflect.Method>();
        Class<?> c = this;
        while (c != null) {
            java.lang.reflect.Method[] all = c.getDeclaredMethods();
            for (int i = 0; i < all.length; i++) {
                out.add(all[i]);
            }
            c = c.getSuperclass();
        }
        collectInterfaceMethods(this, out);
        java.lang.reflect.Method[] arr = new java.lang.reflect.Method[out.size()];
        for (int i = 0; i < arr.length; i++) {
            arr[i] = out.get(i);
        }
        return arr;
    }

    /**
     * Append interface methods not already present, by name and parameter types.
     *
     * De-duplicated on the signature rather than on the Method object: a class that
     * implements an interface has its own Method for the same signature, and
     * returning both would make a caller that dispatches on getMethods() invoke the
     * same logic twice.
     */
    private static void collectInterfaceMethods(
            Class<?> c, java.util.ArrayList<java.lang.reflect.Method> out) {
        while (c != null) {
            Class<?>[] ifaces = c.getInterfaces();
            for (int i = 0; i < ifaces.length; i++) {
                if (ifaces[i] == null) continue;
                java.lang.reflect.Method[] all = ifaces[i].getDeclaredMethods();
                for (int j = 0; j < all.length; j++) {
                    boolean seen = false;
                    for (int k = 0; k < out.size(); k++) {
                        java.lang.reflect.Method m = out.get(k);
                        if (m.getName().equals(all[j].getName())
                                && matches(m.getParameterTypes(), all[j].getParameterTypes())) {
                            seen = true;
                            break;
                        }
                    }
                    if (!seen) out.add(all[j]);
                }
                collectInterfaceMethods(ifaces[i], out);
            }
            c = c.getSuperclass();
        }
    }

    public java.lang.reflect.Field getDeclaredField(String name) throws NoSuchFieldException {
        java.lang.reflect.Field[] all = getDeclaredFields();
        for (int i = 0; i < all.length; i++) {
            if (all[i].getName().equals(name)) {
                return all[i];
            }
        }
        throw new NoSuchFieldException(getName() + "." + name);
    }

    public java.lang.reflect.Field getField(String name) throws NoSuchFieldException {
        Class<?> c = this;
        while (c != null) {
            java.lang.reflect.Field[] all = c.getDeclaredFields();
            for (int i = 0; i < all.length; i++) {
                if ((all[i].getModifiers() & java.lang.reflect.Modifier.PUBLIC) != 0
                        && all[i].getName().equals(name)) {
                    return all[i];
                }
            }
            java.lang.reflect.Field ifaceField = findInterfaceField(c, name);
            if (ifaceField != null) return ifaceField;
            c = c.getSuperclass();
        }
        throw new NoSuchFieldException(getName() + "." + name);
    }

    private static java.lang.reflect.Field findInterfaceField(Class<?> c, String name) {
        Class<?>[] ifaces = c.getInterfaces();
        for (int i = 0; i < ifaces.length; i++) {
            if (ifaces[i] == null) continue;
            java.lang.reflect.Field[] all = ifaces[i].getDeclaredFields();
            for (int j = 0; j < all.length; j++) {
                if ((all[j].getModifiers() & java.lang.reflect.Modifier.PUBLIC) != 0
                        && all[j].getName().equals(name)) {
                    return all[j];
                }
            }
            java.lang.reflect.Field deeper = findInterfaceField(ifaces[i], name);
            if (deeper != null) return deeper;
        }
        return null;
    }

    public java.lang.reflect.Field[] getFields() {
        java.util.ArrayList<java.lang.reflect.Field> out =
                new java.util.ArrayList<java.lang.reflect.Field>();
        Class<?> c = this;
        while (c != null) {
            java.lang.reflect.Field[] all = c.getDeclaredFields();
            for (int i = 0; i < all.length; i++) {
                if ((all[i].getModifiers() & java.lang.reflect.Modifier.PUBLIC) != 0) {
                    out.add(all[i]);
                }
            }
            collectInterfaceFields(c, out);
            c = c.getSuperclass();
        }
        java.lang.reflect.Field[] arr = new java.lang.reflect.Field[out.size()];
        for (int i = 0; i < arr.length; i++) arr[i] = out.get(i);
        return arr;
    }

    private static void collectInterfaceFields(
            Class<?> c, java.util.ArrayList<java.lang.reflect.Field> out) {
        Class<?>[] ifaces = c.getInterfaces();
        for (int i = 0; i < ifaces.length; i++) {
            if (ifaces[i] == null) continue;
            java.lang.reflect.Field[] all = ifaces[i].getDeclaredFields();
            for (int j = 0; j < all.length; j++) {
                if ((all[j].getModifiers() & java.lang.reflect.Modifier.PUBLIC) != 0
                        && !out.contains(all[j])) {
                    out.add(all[j]);
                }
            }
            collectInterfaceFields(ifaces[i], out);
        }
    }

    public java.lang.reflect.Constructor<T> getDeclaredConstructor(Class<?>... parameterTypes)
            throws NoSuchMethodException {
        java.lang.reflect.Constructor<T>[] all = getDeclaredConstructors();
        for (int i = 0; i < all.length; i++) {
            if (matches(all[i].getParameterTypes(), parameterTypes)) {
                return all[i];
            }
        }
        throw new NoSuchMethodException(getName() + ".<init>");
    }

    public java.lang.reflect.Constructor<T> getConstructor(Class<?>... parameterTypes)
            throws NoSuchMethodException {
        java.lang.reflect.Constructor<T> ctor = getDeclaredConstructor(parameterTypes);
        if ((ctor.getModifiers() & java.lang.reflect.Modifier.PUBLIC) == 0) {
            throw new NoSuchMethodException(getName() + ".<init>");
        }
        return ctor;
    }

    @SuppressWarnings("unchecked")
    public java.lang.reflect.Constructor<T>[] getConstructors() {
        java.lang.reflect.Constructor<T>[] all = getDeclaredConstructors();
        int count = 0;
        for (int i = 0; i < all.length; i++) {
            if ((all[i].getModifiers() & java.lang.reflect.Modifier.PUBLIC) != 0) count++;
        }
        if (count == all.length) return all;
        java.lang.reflect.Constructor<T>[] pub = new java.lang.reflect.Constructor[count];
        int idx = 0;
        for (int i = 0; i < all.length; i++) {
            if ((all[i].getModifiers() & java.lang.reflect.Modifier.PUBLIC) != 0) {
                pub[idx++] = all[i];
            }
        }
        return pub;
    }

    @SuppressWarnings("unchecked")
    public T[] getEnumConstants() {
        if (!isEnum()) return null;
        try {
            java.lang.reflect.Method values = getDeclaredMethod("values");
            values.setAccessible(true);
            return (T[]) values.invoke(null);
        } catch (Throwable ignored) {
            return null;
        }
    }

    public java.io.InputStream getResourceAsStream(String name) {
        String resolved = resolveResourceName(name);
        ClassLoader loader = getClassLoader();
        return loader == null ? ClassLoader.getSystemResourceAsStream(resolved)
                : loader.getResourceAsStream(resolved);
    }

    public java.net.URL getResource(String name) {
        String resolved = resolveResourceName(name);
        ClassLoader loader = getClassLoader();
        return loader == null ? ClassLoader.getSystemResource(resolved)
                : loader.getResource(resolved);
    }

    private String resolveResourceName(String name) {
        if (name.startsWith("/")) return name.substring(1);
        Class<?> type = this;
        while (type.isArray()) type = type.getComponentType();
        String className = type.getName();
        int dot = className.lastIndexOf('.');
        return dot < 0 ? name : className.substring(0, dot).replace('.', '/') + "/" + name;
    }

    public String toString() {
        return (isInterface() ? "interface " : "class ") + getName();
    }

    private static boolean matches(Class<?>[] actual, Class<?>[] wanted) {
        if (wanted == null) {
            return actual.length == 0;
        }
        if (actual.length != wanted.length) {
            return false;
        }
        for (int i = 0; i < actual.length; i++) {
            if (actual[i] != wanted[i]) {
                return false;
            }
        }
        return true;
    }

    public <A extends java.lang.annotation.Annotation> A getAnnotation(Class<A> annotationClass) {
        if (annotationClass == null) throw new NullPointerException();
        A result = getDeclaredAnnotation(annotationClass);
        if (result != null) return result;
        if (!isInterface() && annotationClass.isAnnotationPresent(java.lang.annotation.Inherited.class)) {
            Class<?> sup = getSuperclass();
            while (sup != null) {
                result = sup.getDeclaredAnnotation(annotationClass);
                if (result != null) return result;
                sup = sup.getSuperclass();
            }
        }
        return null;
    }

    public boolean isAnnotationPresent(Class<? extends java.lang.annotation.Annotation> annotationClass) {
        return getAnnotation(annotationClass) != null;
    }

    @SuppressWarnings("unchecked")
    public <A extends java.lang.annotation.Annotation> A getDeclaredAnnotation(Class<A> annotationClass) {
        if (annotationClass == null) throw new NullPointerException();
        for (java.lang.annotation.Annotation ann : getDeclaredAnnotations()) {
            if (ann != null && annotationClass.equals(ann.annotationType())) {
                return (A) ann;
            }
        }
        return null;
    }

    @SuppressWarnings("unchecked")
    public <A extends java.lang.annotation.Annotation> A[] getAnnotationsByType(Class<A> annotationClass) {
        if (annotationClass == null) throw new NullPointerException();
        A ann = getAnnotation(annotationClass);
        if (ann != null) {
            A[] arr = (A[]) java.lang.reflect.Array.newInstance(annotationClass, 1);
            arr[0] = ann;
            return arr;
        }
        return (A[]) java.lang.reflect.Array.newInstance(annotationClass, 0);
    }

    public java.lang.annotation.Annotation[] getAnnotations() {
        java.lang.annotation.Annotation[] declared = getDeclaredAnnotations();
        if (isInterface()) return declared;
        Class<?> sup = getSuperclass();
        if (sup == null) return declared;
        java.util.ArrayList<java.lang.annotation.Annotation> list =
                new java.util.ArrayList<java.lang.annotation.Annotation>();
        java.util.HashSet<Class<?>> seen = new java.util.HashSet<Class<?>>();
        for (java.lang.annotation.Annotation a : declared) {
            if (a != null) {
                list.add(a);
                seen.add(a.annotationType());
            }
        }
        while (sup != null) {
            for (java.lang.annotation.Annotation a : sup.getDeclaredAnnotations()) {
                if (a != null) {
                    Class<?> type = a.annotationType();
                    if (!seen.contains(type) &&
                            type.isAnnotationPresent(java.lang.annotation.Inherited.class)) {
                        list.add(a);
                        seen.add(type);
                    }
                }
            }
            sup = sup.getSuperclass();
        }
        return list.toArray(new java.lang.annotation.Annotation[0]);
    }

    public native java.lang.annotation.Annotation[] getDeclaredAnnotations();

    public java.lang.reflect.TypeVariable<Class<T>>[] getTypeParameters() {
        @SuppressWarnings("unchecked")
        java.lang.reflect.TypeVariable<Class<T>>[] none = new java.lang.reflect.TypeVariable[0];
        return none;
    }

    public java.lang.reflect.Type[] getGenericInterfaces() {
        return getInterfaces();
    }

    public java.lang.reflect.Type getGenericSuperclass() {
        return getSuperclass();
    }

    /** The class this one is nested in, from the "Outer$Inner" naming; null at top level. */
    public Class<?> getEnclosingClass() {
        final String name = getName();
        final int dollar = name.lastIndexOf('$');
        if (dollar <= 0 || isArray()) return null;
        try {
            return forName(name.substring(0, dollar));
        } catch (ClassNotFoundException e) {
            return null;
        }
    }

    public Class<?> getDeclaringClass() {
        return isAnonymousClass() ? null : getEnclosingClass();
    }

    public java.lang.reflect.Method getEnclosingMethod() { return null; }

    public java.lang.reflect.Constructor<?> getEnclosingConstructor() { return null; }

    public boolean isAnonymousClass() {
        final String name = getName();
        final int dollar = name.lastIndexOf('$');
        if (dollar <= 0 || dollar == name.length() - 1) return false;
        for (int i = dollar + 1; i < name.length(); i++) {
            if (!Character.isDigit(name.charAt(i))) return false;
        }
        return true;
    }

    public boolean isLocalClass() { return false; }

    public boolean isMemberClass() {
        return getEnclosingClass() != null && !isAnonymousClass();
    }

    public Class<?>[] getClasses() {
        return new Class<?>[0];
    }

    public Class<?>[] getDeclaredClasses() {
        return new Class<?>[0];
    }
}
