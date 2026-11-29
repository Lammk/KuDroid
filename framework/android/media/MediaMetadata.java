package android.media;

import android.graphics.Bitmap;
import android.os.Bundle;
import android.os.Parcel;
import android.os.Parcelable;
import java.util.HashMap;
import java.util.Map;
import java.util.Set;

public final class MediaMetadata implements Parcelable {
    public static final String METADATA_KEY_TITLE = "android.media.metadata.TITLE";
    public static final String METADATA_KEY_ARTIST = "android.media.metadata.ARTIST";
    public static final String METADATA_KEY_DURATION = "android.media.metadata.DURATION";
    public static final String METADATA_KEY_ALBUM = "android.media.metadata.ALBUM";
    public static final String METADATA_KEY_AUTHOR = "android.media.metadata.AUTHOR";
    public static final String METADATA_KEY_WRITER = "android.media.metadata.WRITER";
    public static final String METADATA_KEY_COMPOSER = "android.media.metadata.COMPOSER";
    public static final String METADATA_KEY_DATE = "android.media.metadata.DATE";
    public static final String METADATA_KEY_YEAR = "android.media.metadata.YEAR";
    public static final String METADATA_KEY_GENRE = "android.media.metadata.GENRE";
    public static final String METADATA_KEY_TRACK_NUMBER = "android.media.metadata.TRACK_NUMBER";
    public static final String METADATA_KEY_NUM_TRACKS = "android.media.metadata.NUM_TRACKS";
    public static final String METADATA_KEY_DISC_NUMBER = "android.media.metadata.DISC_NUMBER";
    public static final String METADATA_KEY_ALBUM_ARTIST = "android.media.metadata.ALBUM_ARTIST";
    public static final String METADATA_KEY_ART = "android.media.metadata.ART";
    public static final String METADATA_KEY_ART_URI = "android.media.metadata.ART_URI";
    public static final String METADATA_KEY_ALBUM_ART = "android.media.metadata.ALBUM_ART";
    public static final String METADATA_KEY_ALBUM_ART_URI = "android.media.metadata.ALBUM_ART_URI";
    public static final String METADATA_KEY_USER_RATING = "android.media.metadata.USER_RATING";
    public static final String METADATA_KEY_RATING = "android.media.metadata.RATING";
    public static final String METADATA_KEY_DISPLAY_TITLE = "android.media.metadata.DISPLAY_TITLE";
    public static final String METADATA_KEY_DISPLAY_SUBTITLE = "android.media.metadata.DISPLAY_SUBTITLE";
    public static final String METADATA_KEY_DISPLAY_DESCRIPTION = "android.media.metadata.DISPLAY_DESCRIPTION";
    public static final String METADATA_KEY_DISPLAY_ICON = "android.media.metadata.DISPLAY_ICON";
    public static final String METADATA_KEY_DISPLAY_ICON_URI = "android.media.metadata.DISPLAY_ICON_URI";
    public static final String METADATA_KEY_MEDIA_ID = "android.media.metadata.MEDIA_ID";
    public static final String METADATA_KEY_MEDIA_URI = "android.media.metadata.MEDIA_URI";

    private final Map<String, Object> mValues;

    private MediaMetadata(Map<String, Object> values) {
        mValues = new HashMap<String, Object>(values);
    }

    public boolean containsKey(String key) { return mValues.containsKey(key); }

    public CharSequence getText(String key) {
        Object v = mValues.get(key);
        return v instanceof CharSequence ? (CharSequence) v : null;
    }

    public String getString(String key) {
        CharSequence text = getText(key);
        return text != null ? text.toString() : null;
    }

    public long getLong(String key) {
        Object v = mValues.get(key);
        return v instanceof Number ? ((Number) v).longValue() : 0L;
    }

    public Rating getRating(String key) {
        Object v = mValues.get(key);
        return v instanceof Rating ? (Rating) v : null;
    }

    public Bitmap getBitmap(String key) {
        Object v = mValues.get(key);
        return v instanceof Bitmap ? (Bitmap) v : null;
    }

    public int size() { return mValues.size(); }
    public Set<String> keySet() { return mValues.keySet(); }

    public MediaDescription getDescription() {
        return new MediaDescription.Builder()
                .setMediaId(getString(METADATA_KEY_MEDIA_ID))
                .setTitle(getText(METADATA_KEY_DISPLAY_TITLE) != null
                        ? getText(METADATA_KEY_DISPLAY_TITLE) : getText(METADATA_KEY_TITLE))
                .setSubtitle(getText(METADATA_KEY_DISPLAY_SUBTITLE))
                .setDescription(getText(METADATA_KEY_DISPLAY_DESCRIPTION))
                .setIconBitmap(getBitmap(METADATA_KEY_DISPLAY_ICON))
                .build();
    }

    @Override public int describeContents() { return 0; }
    @Override public void writeToParcel(Parcel dest, int flags) {}

    public static final Creator<MediaMetadata> CREATOR = new Creator<MediaMetadata>() {
        @Override public MediaMetadata createFromParcel(Parcel in) {
            return new Builder().build();
        }
        @Override public MediaMetadata[] newArray(int size) {
            return new MediaMetadata[size];
        }
    };

    public static final class Builder {
        private final Map<String, Object> mValues = new HashMap<String, Object>();

        public Builder() {}

        public Builder(MediaMetadata source) {
            if (source != null) mValues.putAll(source.mValues);
        }

        public Builder putText(String key, CharSequence value) {
            mValues.put(key, value);
            return this;
        }

        public Builder putString(String key, String value) {
            mValues.put(key, value);
            return this;
        }

        public Builder putLong(String key, long value) {
            mValues.put(key, Long.valueOf(value));
            return this;
        }

        public Builder putRating(String key, Rating value) {
            mValues.put(key, value);
            return this;
        }

        public Builder putBitmap(String key, Bitmap value) {
            mValues.put(key, value);
            return this;
        }

        public MediaMetadata build() {
            return new MediaMetadata(mValues);
        }
    }
}
