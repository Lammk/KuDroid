package android.text;

/** A span that can be written to a Parcel. */
public interface ParcelableSpan extends android.os.Parcelable {
    int getSpanTypeId();
}
