package android.hardware.usb;

import android.os.Parcel;
import android.os.Parcelable;

/** Represents a connected USB peripheral device. */
public class UsbDevice implements Parcelable {
    private final String mName;
    private final int mVendorId;
    private final int mProductId;
    private final int mClass;
    private final int mSubclass;
    private final int mProtocol;

    public UsbDevice(String name, int vendorId, int productId,
            int deviceClass, int subClass, int protocol) {
        mName = name != null ? name : "";
        mVendorId = vendorId;
        mProductId = productId;
        mClass = deviceClass;
        mSubclass = subClass;
        mProtocol = protocol;
    }

    public String getDeviceName() { return mName; }
    public String getManufacturerName() { return null; }
    public String getProductName() { return null; }
    public String getVersion() { return "1.0"; }
    public String getSerialNumber() { return null; }
    public int getDeviceId() { return getDeviceId(mName); }
    public int getVendorId() { return mVendorId; }
    public int getProductId() { return mProductId; }
    public int getDeviceClass() { return mClass; }
    public int getDeviceSubclass() { return mSubclass; }
    public int getDeviceProtocol() { return mProtocol; }
    public int getConfigurationCount() { return 0; }
    public int getInterfaceCount() { return 0; }

    public static int getDeviceId(String name) {
        return name != null ? name.hashCode() : 0;
    }

    public static String getDeviceName(int id) {
        return Integer.toString(id);
    }

    @Override
    public int describeContents() { return 0; }

    @Override
    public void writeToParcel(Parcel parcel, int flags) {
        parcel.writeString(mName);
        parcel.writeInt(mVendorId);
        parcel.writeInt(mProductId);
        parcel.writeInt(mClass);
        parcel.writeInt(mSubclass);
        parcel.writeInt(mProtocol);
    }

    public static final Creator<UsbDevice> CREATOR = new Creator<UsbDevice>() {
        @Override
        public UsbDevice createFromParcel(Parcel in) {
            return new UsbDevice(in.readString(), in.readInt(), in.readInt(),
                    in.readInt(), in.readInt(), in.readInt());
        }

        @Override
        public UsbDevice[] newArray(int size) {
            return new UsbDevice[size];
        }
    };
}
