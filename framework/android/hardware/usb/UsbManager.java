package android.hardware.usb;

import android.app.PendingIntent;
import java.util.HashMap;

/** System service for enumerating and communicating with USB peripherals. */
public class UsbManager {
    public static final String ACTION_USB_DEVICE_ATTACHED =
            "android.hardware.usb.action.USB_DEVICE_ATTACHED";
    public static final String ACTION_USB_DEVICE_DETACHED =
            "android.hardware.usb.action.USB_DEVICE_DETACHED";
    public static final String ACTION_USB_ACCESSORY_ATTACHED =
            "android.hardware.usb.action.USB_ACCESSORY_ATTACHED";
    public static final String ACTION_USB_ACCESSORY_DETACHED =
            "android.hardware.usb.action.USB_ACCESSORY_DETACHED";
    public static final String EXTRA_DEVICE = "device";
    public static final String EXTRA_ACCESSORY = "accessory";
    public static final String EXTRA_PERMISSION_GRANTED = "permission";

    public UsbManager() {}

    public HashMap<String, UsbDevice> getDeviceList() {
        return new HashMap<String, UsbDevice>();
    }

    public boolean hasPermission(UsbDevice device) {
        return false;
    }

    public void requestPermission(UsbDevice device, PendingIntent pi) {}
}
