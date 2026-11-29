package sun.misc;

import java.lang.reflect.Field;

public final class Unsafe {
    private static final Unsafe theUnsafe = new Unsafe();
    private static final Unsafe THE_ONE = theUnsafe;

    private Unsafe() {}

    public static Unsafe getUnsafe() {
        return theUnsafe;
    }

    public static Unsafe getUnsafeInstance() {
        return theUnsafe;
    }

    public native Object allocateInstance(Class<?> clazz) throws InstantiationException;

    public native boolean compareAndSwapInt(Object obj, long offset, int expectedValue, int newValue);
    public native boolean compareAndSwapLong(Object obj, long offset, long expectedValue, long newValue);
    public native boolean compareAndSwapObject(Object obj, long offset, Object expectedValue, Object newValue);

    public native int getAndAddInt(Object obj, long offset, int delta);
    public native long getAndAddLong(Object obj, long offset, long delta);
    public native int getAndSetInt(Object obj, long offset, int newValue);
    public native long getAndSetLong(Object obj, long offset, long newValue);
    public native Object getAndSetObject(Object obj, long offset, Object newValue);

    public native boolean getBoolean(Object obj, long offset);
    public native void putBoolean(Object obj, long offset, boolean newValue);
    public native boolean getBooleanVolatile(Object obj, long offset);
    public native void putBooleanVolatile(Object obj, long offset, boolean newValue);

    public native byte getByte(Object obj, long offset);
    public native void putByte(Object obj, long offset, byte newValue);
    public native byte getByteVolatile(Object obj, long offset);
    public native void putByteVolatile(Object obj, long offset, byte newValue);

    public native short getShort(Object obj, long offset);
    public native void putShort(Object obj, long offset, short newValue);
    public native short getShortVolatile(Object obj, long offset);
    public native void putShortVolatile(Object obj, long offset, short newValue);

    public native char getChar(Object obj, long offset);
    public native void putChar(Object obj, long offset, char newValue);
    public native char getCharVolatile(Object obj, long offset);
    public native void putCharVolatile(Object obj, long offset, char newValue);

    public native int getInt(Object obj, long offset);
    public native void putInt(Object obj, long offset, int newValue);

    public native long getLong(Object obj, long offset);
    public native void putLong(Object obj, long offset, long newValue);

    public native float getFloat(Object obj, long offset);
    public native void putFloat(Object obj, long offset, float newValue);
    public native float getFloatVolatile(Object obj, long offset);
    public native void putFloatVolatile(Object obj, long offset, float newValue);

    public native double getDouble(Object obj, long offset);
    public native void putDouble(Object obj, long offset, double newValue);
    public native double getDoubleVolatile(Object obj, long offset);
    public native void putDoubleVolatile(Object obj, long offset, double newValue);

    public native Object getObject(Object obj, long offset);
    public native void putObject(Object obj, long offset, Object newValue);

    public native int getIntVolatile(Object obj, long offset);
    public native void putIntVolatile(Object obj, long offset, int newValue);

    public native long getLongVolatile(Object obj, long offset);
    public native void putLongVolatile(Object obj, long offset, long newValue);

    public native Object getObjectVolatile(Object obj, long offset);
    public native void putObjectVolatile(Object obj, long offset, Object newValue);

    public native void putOrderedInt(Object obj, long offset, int newValue);
    public native void putOrderedLong(Object obj, long offset, long newValue);
    public native void putOrderedObject(Object obj, long offset, Object newValue);

    public native long objectFieldOffset(Field field);

    public native int arrayBaseOffset(Class<?> clazz);
    public native int arrayIndexScale(Class<?> clazz);
    public native int addressSize();
    public native int pageSize();

    public native void loadFence();
    public native void storeFence();
    public native void fullFence();

    public native void park(boolean isAbsolute, long time);
    public native void unpark(Object thread);
}
