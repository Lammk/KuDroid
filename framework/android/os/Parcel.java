package android.os;

import java.util.ArrayList;
import java.util.List;

/** Serialize values into a parcel. */







public final class Parcel {
    private final List<Object> mItems = new ArrayList<Object>();
    private int mReadPos = 0;

    private Parcel() {
    }

    public static Parcel obtain() {
        return new Parcel();
    }

    /** Reset parcel contents when recycling. */
    public void recycle() {
        mItems.clear();
        mReadPos = 0;
    }

    public int dataSize() {
        return mItems.size();
    }

    public int dataPosition() {
        return mReadPos;
    }

    public int dataAvail() {
        int rem = mItems.size() - mReadPos;
        return rem > 0 ? rem : 0;
    }

    public void setDataPosition(int pos) {
        mReadPos = (pos < 0) ? 0 : pos;
    }

    public void writeInterfaceToken(String interfaceName) {
        writeItem(interfaceName);
    }

    public void enforceInterface(String interfaceName) {
        Object o = next();
        if (interfaceName != null && o != null && !interfaceName.equals(o)) {
            throw new SecurityException("Binder invocation to an incorrect interface: " + o);
        }
    }

    public void writeNoException() {
        writeInt(0);
    }

    public void readException() {
        int code = readInt();
        if (code != 0) {
            String msg = readString();
            throw new RuntimeException(msg != null ? msg : ("Remote exception code " + code));
        }
    }

    private void writeItem(Object value) {
        if (mReadPos < mItems.size()) {
            mItems.set(mReadPos, value);
        } else {
            while (mItems.size() < mReadPos) {
                mItems.add(null);
            }
            mItems.add(value);
        }
        mReadPos++;
    }

    public void writeInt(int value) {
        writeItem(Integer.valueOf(value));
    }

    public int readInt() {
        Object o = next();
        return (o instanceof Integer) ? ((Integer) o).intValue() : 0;
    }

    public void writeLong(long value) {
        writeItem(Long.valueOf(value));
    }

    public long readLong() {
        Object o = next();
        return (o instanceof Long) ? ((Long) o).longValue() : 0L;
    }

    public void writeFloat(float value) {
        writeItem(Float.valueOf(value));
    }

    public float readFloat() {
        Object o = next();
        return (o instanceof Float) ? ((Float) o).floatValue() : 0.0f;
    }

    public void writeDouble(double value) {
        writeItem(Double.valueOf(value));
    }

    public double readDouble() {
        Object o = next();
        return (o instanceof Double) ? ((Double) o).doubleValue() : 0.0;
    }

    public void writeString(String value) {
        writeItem(value);
    }

    public String readString() {
        Object o = next();
        return (o instanceof String) ? (String) o : null;
    }

    public void writeByte(byte value) {
        writeItem(Byte.valueOf(value));
    }

    public byte readByte() {
        Object o = next();
        return (o instanceof Byte) ? ((Byte) o).byteValue() : 0;
    }

    public void writeByteArray(byte[] value) {
        writeItem(value);
    }

    public byte[] readByteArray() {
        Object o = next();
        return (o instanceof byte[]) ? (byte[]) o : null;
    }

    public void writeIntArray(int[] value) {
        writeItem(value);
    }

    public int[] readIntArray() {
        Object o = next();
        return (o instanceof int[]) ? (int[]) o : null;
    }

    public void writeStringArray(String[] value) {
        writeItem(value);
    }

    public String[] readStringArray() {
        Object o = next();
        return (o instanceof String[]) ? (String[]) o : null;
    }

    public void writeValue(Object value) {
        writeItem(value);
    }

    public Object readValue(ClassLoader loader) {
        return next();
    }

    public void writeParcelable(Parcelable value, int flags) {
        if (value == null) {
            writeItem(null);
            return;
        }
        writeItem(value.getClass().getName());
        value.writeToParcel(this, flags);
    }

    public void writeBundle(Bundle value) {
        writeItem(value);
    }

    public Bundle readBundle() {
        Object o = next();
        return (o instanceof Bundle) ? (Bundle) o : null;
    }

    public void writeBooleanArray(boolean[] value) {
        writeItem(value);
    }

    public boolean[] readBooleanArray() {
        Object o = next();
        return (o instanceof boolean[]) ? (boolean[]) o : null;
    }

    public void writeStrongBinder(IBinder value) {
        writeItem(value);
    }

    public void writeStrongInterface(IInterface value) {
        writeStrongBinder(value == null ? null : value.asBinder());
    }

    public IBinder readStrongBinder() {
        Object o = next();
        return (o instanceof IBinder) ? (IBinder) o : null;
    }

    public void readByteArray(byte[] val) {
        byte[] ba = readByteArray();
        if (ba != null && val != null) {
            if (ba.length != val.length) {
                throw new RuntimeException("bad array lengths");
            }
            System.arraycopy(ba, 0, val, 0, ba.length);
        }
    }

    public <T extends Parcelable> void writeTypedObject(T val, int parcelableFlags) {
        if (val != null) {
            writeInt(1);
            val.writeToParcel(this, parcelableFlags);
        } else {
            writeInt(0);
        }
    }

    public <T> T readTypedObject(Parcelable.Creator<T> c) {
        if (readInt() != 0) {
            return c.createFromParcel(this);
        }
        return null;
    }

    public <T extends Parcelable> void writeTypedArray(T[] val, int parcelableFlags) {
        if (val == null) {
            writeInt(-1);
            return;
        }
        writeInt(val.length);
        for (int i = 0; i < val.length; i++) {
            writeTypedObject(val[i], parcelableFlags);
        }
    }

    public <T> T[] createTypedArray(Parcelable.Creator<T> c) {
        int n = readInt();
        if (n < 0) return null;
        T[] arr = c.newArray(n);
        for (int i = 0; i < n; i++) {
            arr[i] = readTypedObject(c);
        }
        return arr;
    }

    public byte[] marshall() {
        return new byte[0];
    }

    public void unmarshall(byte[] data, int offset, int length) {}

    private Object next() {
        if (mReadPos < 0 || mReadPos >= mItems.size()) return null;
        return mItems.get(mReadPos++);
    }

    public Bundle readBundle(ClassLoader loader) {
        Object o = next();
        if (o instanceof Bundle) {
            Bundle b = (Bundle) o;
            if (loader != null) b.setClassLoader(loader);
            return b;
        }
        return null;
    }

    @SuppressWarnings("unchecked")
    public <T extends Parcelable> T readParcelable(ClassLoader loader) {
        Object name = next();
        if (name == null) return null;
        try {
            Class<?> clazz = (loader != null) ? Class.forName((String) name, true, loader) : Class.forName((String) name);
            java.lang.reflect.Field field = clazz.getField("CREATOR");
            Parcelable.Creator<?> creator = (Parcelable.Creator<?>) field.get(null);
            return (T) creator.createFromParcel(this);
        } catch (Exception e) {
            return null;
        }
    }

    public void writeSerializable(java.io.Serializable s) {
        writeItem(s);
    }

    public java.io.Serializable readSerializable() {
        Object o = next();
        return (o instanceof java.io.Serializable) ? (java.io.Serializable) o : null;
    }

    public void writeStringList(List<String> val) {
        if (val == null) {
            writeInt(-1);
            return;
        }
        writeInt(val.size());
        for (String s : val) {
            writeString(s);
        }
    }

    public void readStringList(List<String> list) {
        int n = readInt();
        if (n < 0 || list == null) return;
        list.clear();
        for (int i = 0; i < n; i++) {
            list.add(readString());
        }
    }

    public ArrayList<String> createStringArrayList() {
        int n = readInt();
        if (n < 0) return null;
        ArrayList<String> list = new ArrayList<String>(n);
        for (int i = 0; i < n; i++) {
            list.add(readString());
        }
        return list;
    }

    public <T extends Parcelable> void writeTypedList(List<T> val) {
        if (val == null) {
            writeInt(-1);
            return;
        }
        writeInt(val.size());
        for (T item : val) {
            if (item != null) {
                writeInt(1);
                item.writeToParcel(this, 0);
            } else {
                writeInt(0);
            }
        }
    }

    public <T> ArrayList<T> createTypedArrayList(Parcelable.Creator<T> c) {
        int n = readInt();
        if (n < 0) return null;
        ArrayList<T> list = new ArrayList<T>(n);
        for (int i = 0; i < n; i++) {
            if (readInt() != 0) {
                list.add(c.createFromParcel(this));
            } else {
                list.add(null);
            }
        }
        return list;
    }

    public byte[] createByteArray() {
        return readByteArray();
    }

    public int[] createIntArray() {
        return readIntArray();
    }

    public boolean[] createBooleanArray() {
        return readBooleanArray();
    }

    public String[] createStringArray() {
        return readStringArray();
    }
}
