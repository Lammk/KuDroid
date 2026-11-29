package android.media;

import android.os.Parcel;
import android.os.Parcelable;

public final class AudioAttributes implements Parcelable {
    public static final int USAGE_UNKNOWN = 0;
    public static final int USAGE_MEDIA = 1;
    public static final int USAGE_VOICE_COMMUNICATION = 2;
    public static final int USAGE_VOICE_COMMUNICATION_SIGNALLING = 3;
    public static final int USAGE_ALARM = 4;
    public static final int USAGE_NOTIFICATION = 5;
    public static final int USAGE_NOTIFICATION_RINGTONE = 6;
    public static final int USAGE_NOTIFICATION_COMMUNICATION_REQUEST = 7;
    public static final int USAGE_NOTIFICATION_COMMUNICATION_INSTANT = 8;
    public static final int USAGE_NOTIFICATION_COMMUNICATION_DELAYED = 9;
    public static final int USAGE_NOTIFICATION_EVENT = 10;
    public static final int USAGE_ASSISTANCE_ACCESSIBILITY = 11;
    public static final int USAGE_ASSISTANCE_NAVIGATION_GUIDANCE = 12;
    public static final int USAGE_ASSISTANCE_SONIFICATION = 13;
    public static final int USAGE_GAME = 14;
    public static final int USAGE_VIRTUAL_SOURCE = 15;
    public static final int USAGE_ASSISTANT = 16;

    public static final int CONTENT_TYPE_UNKNOWN = 0;
    public static final int CONTENT_TYPE_SPEECH = 1;
    public static final int CONTENT_TYPE_MUSIC = 2;
    public static final int CONTENT_TYPE_MOVIE = 3;
    public static final int CONTENT_TYPE_SONIFICATION = 4;

    public static final int FLAG_AUDIBILITY_ENFORCED = 1;
    public static final int FLAG_HW_AV_SYNC = 16;
    public static final int FLAG_LOW_LATENCY = 256;

    public static final int ALLOW_CAPTURE_BY_ALL = 1;
    public static final int ALLOW_CAPTURE_BY_SYSTEM = 2;
    public static final int ALLOW_CAPTURE_BY_NONE = 3;

    public static final int SPATIALIZATION_BEHAVIOR_AUTO = 0;
    public static final int SPATIALIZATION_BEHAVIOR_NEVER = 1;

    private int mUsage = USAGE_UNKNOWN;
    private int mContentType = CONTENT_TYPE_UNKNOWN;
    private int mFlags = 0;
    private int mAllowedCapturePolicy = ALLOW_CAPTURE_BY_ALL;
    private boolean mHapticChannelsMuted = true;
    private int mSpatializationBehavior = SPATIALIZATION_BEHAVIOR_AUTO;

    public AudioAttributes() {}

    public int getUsage() { return mUsage; }
    public int getContentType() { return mContentType; }
    public int getFlags() { return mFlags; }
    public int getAllowedCapturePolicy() { return mAllowedCapturePolicy; }
    public boolean areHapticChannelsMuted() { return mHapticChannelsMuted; }
    public int getSpatializationBehavior() { return mSpatializationBehavior; }

    public int getVolumeControlStream() {
        switch (mUsage) {
            case USAGE_VOICE_COMMUNICATION:
                return AudioManager.STREAM_VOICE_CALL;
            case USAGE_ALARM:
                return AudioManager.STREAM_ALARM;
            case USAGE_NOTIFICATION_RINGTONE:
                return AudioManager.STREAM_RING;
            case USAGE_NOTIFICATION:
            case USAGE_NOTIFICATION_COMMUNICATION_REQUEST:
            case USAGE_NOTIFICATION_COMMUNICATION_INSTANT:
            case USAGE_NOTIFICATION_COMMUNICATION_DELAYED:
            case USAGE_NOTIFICATION_EVENT:
                return AudioManager.STREAM_NOTIFICATION;
            case USAGE_ASSISTANCE_SONIFICATION:
                return AudioManager.STREAM_SYSTEM;
            default:
                return AudioManager.STREAM_MUSIC;
        }
    }

    public static class Builder {
        private int mUsage = USAGE_UNKNOWN;
        private int mContentType = CONTENT_TYPE_UNKNOWN;
        private int mFlags = 0;
        private int mAllowedCapturePolicy = ALLOW_CAPTURE_BY_ALL;
        private boolean mHapticChannelsMuted = true;
        private int mSpatializationBehavior = SPATIALIZATION_BEHAVIOR_AUTO;

        public Builder() {}

        public Builder(AudioAttributes aa) {
            if (aa != null) {
                mUsage = aa.mUsage;
                mContentType = aa.mContentType;
                mFlags = aa.mFlags;
                mAllowedCapturePolicy = aa.mAllowedCapturePolicy;
                mHapticChannelsMuted = aa.mHapticChannelsMuted;
                mSpatializationBehavior = aa.mSpatializationBehavior;
            }
        }

        public Builder setUsage(int usage) {
            mUsage = usage;
            return this;
        }

        public Builder setContentType(int contentType) {
            mContentType = contentType;
            return this;
        }

        public Builder setFlags(int flags) {
            mFlags = flags;
            return this;
        }

        public Builder setAllowedCapturePolicy(int capturePolicy) {
            mAllowedCapturePolicy = capturePolicy;
            return this;
        }

        public Builder setHapticChannelsMuted(boolean muted) {
            mHapticChannelsMuted = muted;
            return this;
        }

        public Builder setSpatializationBehavior(int sb) {
            mSpatializationBehavior = sb;
            return this;
        }

        public AudioAttributes build() {
            AudioAttributes aa = new AudioAttributes();
            aa.mUsage = mUsage;
            aa.mContentType = mContentType;
            aa.mFlags = mFlags;
            aa.mAllowedCapturePolicy = mAllowedCapturePolicy;
            aa.mHapticChannelsMuted = mHapticChannelsMuted;
            aa.mSpatializationBehavior = mSpatializationBehavior;
            return aa;
        }
    }

    @Override
    public boolean equals(Object o) {
        if (this == o) return true;
        if (!(o instanceof AudioAttributes)) return false;
        AudioAttributes that = (AudioAttributes) o;
        return mUsage == that.mUsage
                && mContentType == that.mContentType
                && mFlags == that.mFlags
                && mAllowedCapturePolicy == that.mAllowedCapturePolicy
                && mHapticChannelsMuted == that.mHapticChannelsMuted
                && mSpatializationBehavior == that.mSpatializationBehavior;
    }

    @Override
    public int hashCode() {
        int h = mUsage;
        h = 31 * h + mContentType;
        h = 31 * h + mFlags;
        h = 31 * h + mAllowedCapturePolicy;
        h = 31 * h + (mHapticChannelsMuted ? 1 : 0);
        h = 31 * h + mSpatializationBehavior;
        return h;
    }

    public int describeContents() { return 0; }
    public void writeToParcel(Parcel dest, int flags) {}
}
