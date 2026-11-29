package android.media;

import android.graphics.Bitmap;
import android.net.Uri;
import android.os.Bundle;
import android.os.Parcel;
import android.os.Parcelable;

public final class MediaDescription implements Parcelable {
    private final String mMediaId;
    private final CharSequence mTitle;
    private final CharSequence mSubtitle;
    private final CharSequence mDescription;
    private final Bitmap mIcon;
    private final Uri mIconUri;
    private final Bundle mExtras;
    private final Uri mMediaUri;

    private MediaDescription(String mediaId, CharSequence title, CharSequence subtitle,
            CharSequence description, Bitmap icon, Uri iconUri, Bundle extras, Uri mediaUri) {
        mMediaId = mediaId;
        mTitle = title;
        mSubtitle = subtitle;
        mDescription = description;
        mIcon = icon;
        mIconUri = iconUri;
        mExtras = extras;
        mMediaUri = mediaUri;
    }

    public String getMediaId() { return mMediaId; }
    public CharSequence getTitle() { return mTitle; }
    public CharSequence getSubtitle() { return mSubtitle; }
    public CharSequence getDescription() { return mDescription; }
    public Bitmap getIconBitmap() { return mIcon; }
    public Uri getIconUri() { return mIconUri; }
    public Bundle getExtras() { return mExtras; }
    public Uri getMediaUri() { return mMediaUri; }

    @Override public int describeContents() { return 0; }
    @Override public void writeToParcel(Parcel dest, int flags) {}

    public static final Creator<MediaDescription> CREATOR = new Creator<MediaDescription>() {
        @Override public MediaDescription createFromParcel(Parcel in) {
            return new Builder().build();
        }
        @Override public MediaDescription[] newArray(int size) {
            return new MediaDescription[size];
        }
    };

    public static class Builder {
        private String mMediaId;
        private CharSequence mTitle;
        private CharSequence mSubtitle;
        private CharSequence mDescription;
        private Bitmap mIcon;
        private Uri mIconUri;
        private Bundle mExtras;
        private Uri mMediaUri;

        public Builder() {}
        public Builder setMediaId(String mediaId) { mMediaId = mediaId; return this; }
        public Builder setTitle(CharSequence title) { mTitle = title; return this; }
        public Builder setSubtitle(CharSequence subtitle) { mSubtitle = subtitle; return this; }
        public Builder setDescription(CharSequence description) { mDescription = description; return this; }
        public Builder setIconBitmap(Bitmap icon) { mIcon = icon; return this; }
        public Builder setIconUri(Uri iconUri) { mIconUri = iconUri; return this; }
        public Builder setExtras(Bundle extras) { mExtras = extras; return this; }
        public Builder setMediaUri(Uri mediaUri) { mMediaUri = mediaUri; return this; }

        public MediaDescription build() {
            return new MediaDescription(
                    mMediaId, mTitle, mSubtitle, mDescription, mIcon, mIconUri, mExtras, mMediaUri);
        }
    }
}
