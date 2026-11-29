package android.app;

import android.content.Context;
import android.content.Intent;
import android.os.Bundle;

/** A token that grants another application permission to perform an operation. */
public final class PendingIntent implements android.os.Parcelable {
    /** A PendingIntent is process-local here, so it cannot travel through a Parcel. */
    public static final android.os.Parcelable.Creator<PendingIntent> CREATOR =
            new android.os.Parcelable.Creator<PendingIntent>() {
                @Override
                public PendingIntent createFromParcel(android.os.Parcel in) {
                    return null;
                }

                @Override
                public PendingIntent[] newArray(int size) {
                    return new PendingIntent[size];
                }
            };

    public static final int FLAG_ONE_SHOT = 1 << 30;
    public static final int FLAG_NO_CREATE = 1 << 29;
    public static final int FLAG_CANCEL_CURRENT = 1 << 28;
    public static final int FLAG_UPDATE_CURRENT = 1 << 27;
    public static final int FLAG_IMMUTABLE = 1 << 26;
    public static final int FLAG_MUTABLE = 1 << 25;

    private static final int KIND_ACTIVITY = 1;
    private static final int KIND_BROADCAST = 2;
    private static final int KIND_SERVICE = 3;
    private static final int KIND_FOREGROUND_SERVICE = 4;

    private final Intent mIntent;
    private final int mKind;
    private final String mCreatorPackage;

    private PendingIntent(Context context, Intent intent, int kind) {
        mIntent = intent;
        mKind = kind;
        mCreatorPackage = context != null ? context.getPackageName() : "";
    }

    @Override
    public int describeContents() {
        return 0;
    }

    @Override
    public void writeToParcel(android.os.Parcel out, int flags) {}

    public static PendingIntent getActivity(Context context, int requestCode,
                                            Intent intent, int flags) {
        return new PendingIntent(context, intent, KIND_ACTIVITY);
    }

    public static PendingIntent getActivity(Context context, int requestCode,
                                            Intent intent, int flags, Bundle options) {
        return new PendingIntent(context, intent, KIND_ACTIVITY);
    }

    public static PendingIntent getBroadcast(Context context, int requestCode,
                                             Intent intent, int flags) {
        return new PendingIntent(context, intent, KIND_BROADCAST);
    }

    public static PendingIntent getService(Context context, int requestCode,
                                           Intent intent, int flags) {
        return new PendingIntent(context, intent, KIND_SERVICE);
    }

    public static PendingIntent getForegroundService(Context context, int requestCode,
                                                     Intent intent, int flags) {
        return new PendingIntent(context, intent, KIND_FOREGROUND_SERVICE);
    }

    public boolean isActivity() { return mKind == KIND_ACTIVITY; }
    public boolean isBroadcast() { return mKind == KIND_BROADCAST; }
    public boolean isService() { return mKind == KIND_SERVICE; }
    public boolean isForegroundService() { return mKind == KIND_FOREGROUND_SERVICE; }

    public String getCreatorPackage() { return mCreatorPackage; }
    public String getTargetPackage() { return mCreatorPackage; }

    public Intent getIntent() { return mIntent; }

    public void send() {}
    public void send(Bundle options) {}
    public void send(int code) {}
    public void send(Context context, int code, Intent intent) {}
    public void cancel() {}

    public interface OnFinished {
        void onSendFinished(PendingIntent pendingIntent, Intent intent, int resultCode,
                String resultData, Bundle resultExtras);
    }
}
