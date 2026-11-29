package android.media.session;

import android.os.Bundle;
import android.os.Parcel;
import android.os.Parcelable;
import android.os.SystemClock;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;

public final class PlaybackState implements Parcelable {
    public static final long ACTION_STOP = 1L << 0;
    public static final long ACTION_PAUSE = 1L << 1;
    public static final long ACTION_PLAY = 1L << 2;
    public static final long ACTION_REWIND = 1L << 3;
    public static final long ACTION_SKIP_TO_PREVIOUS = 1L << 4;
    public static final long ACTION_SKIP_TO_NEXT = 1L << 5;
    public static final long ACTION_FAST_FORWARD = 1L << 6;
    public static final long ACTION_SET_RATING = 1L << 7;
    public static final long ACTION_SEEK_TO = 1L << 8;
    public static final long ACTION_PLAY_PAUSE = 1L << 9;
    public static final long ACTION_PLAY_FROM_MEDIA_ID = 1L << 10;
    public static final long ACTION_PLAY_FROM_SEARCH = 1L << 11;
    public static final long ACTION_SKIP_TO_QUEUE_ITEM = 1L << 12;
    public static final long ACTION_PLAY_FROM_URI = 1L << 13;
    public static final long ACTION_PREPARE = 1L << 14;
    public static final long ACTION_PREPARE_FROM_MEDIA_ID = 1L << 15;
    public static final long ACTION_PREPARE_FROM_SEARCH = 1L << 16;
    public static final long ACTION_PREPARE_FROM_URI = 1L << 17;
    public static final long ACTION_SET_PLAYBACK_SPEED = 1L << 22;

    public static final int STATE_NONE = 0;
    public static final int STATE_STOPPED = 1;
    public static final int STATE_PAUSED = 2;
    public static final int STATE_PLAYING = 3;
    public static final int STATE_FAST_FORWARDING = 4;
    public static final int STATE_REWINDING = 5;
    public static final int STATE_BUFFERING = 6;
    public static final int STATE_ERROR = 7;
    public static final int STATE_CONNECTING = 8;
    public static final int STATE_SKIPPING_TO_PREVIOUS = 9;
    public static final int STATE_SKIPPING_TO_NEXT = 10;
    public static final int STATE_SKIPPING_TO_QUEUE_ITEM = 11;

    public static final long PLAYBACK_POSITION_UNKNOWN = -1L;

    private final int mState;
    private final long mPosition;
    private final long mBufferedPosition;
    private final float mSpeed;
    private final long mActions;
    private final CharSequence mErrorMessage;
    private final long mUpdateTime;
    private final List<CustomAction> mCustomActions;
    private final long mActiveItemId;
    private final Bundle mExtras;

    private PlaybackState(int state, long position, long updateTime, float speed,
            long bufferedPosition, long transportControls, List<CustomAction> customActions,
            long activeItemId, CharSequence error, Bundle extras) {
        mState = state;
        mPosition = position;
        mUpdateTime = updateTime;
        mSpeed = speed;
        mBufferedPosition = bufferedPosition;
        mActions = transportControls;
        mCustomActions = customActions == null
                ? Collections.<CustomAction>emptyList()
                : new ArrayList<CustomAction>(customActions);
        mActiveItemId = activeItemId;
        mErrorMessage = error;
        mExtras = extras;
    }

    public int getState() { return mState; }
    public long getPosition() { return mPosition; }
    public long getBufferedPosition() { return mBufferedPosition; }
    public float getPlaybackSpeed() { return mSpeed; }
    public long getActions() { return mActions; }
    public List<CustomAction> getCustomActions() { return mCustomActions; }
    public CharSequence getErrorMessage() { return mErrorMessage; }
    public long getLastPositionUpdateTime() { return mUpdateTime; }
    public long getActiveQueueItemId() { return mActiveItemId; }
    public Bundle getExtras() { return mExtras; }

    @Override public int describeContents() { return 0; }
    @Override public void writeToParcel(Parcel dest, int flags) {}

    public static final Creator<PlaybackState> CREATOR = new Creator<PlaybackState>() {
        @Override public PlaybackState createFromParcel(Parcel in) {
            return new Builder().build();
        }
        @Override public PlaybackState[] newArray(int size) {
            return new PlaybackState[size];
        }
    };

    public static final class CustomAction implements Parcelable {
        private final String mAction;
        private final CharSequence mName;
        private final int mIcon;
        private final Bundle mExtras;

        private CustomAction(String action, CharSequence name, int icon, Bundle extras) {
            mAction = action;
            mName = name;
            mIcon = icon;
            mExtras = extras;
        }

        public String getAction() { return mAction; }
        public CharSequence getName() { return mName; }
        public int getIcon() { return mIcon; }
        public Bundle getExtras() { return mExtras; }

        @Override public int describeContents() { return 0; }
        @Override public void writeToParcel(Parcel dest, int flags) {}

        public static final Creator<CustomAction> CREATOR = new Creator<CustomAction>() {
            @Override public CustomAction createFromParcel(Parcel in) {
                return new CustomAction("", "", 0, null);
            }
            @Override public CustomAction[] newArray(int size) {
                return new CustomAction[size];
            }
        };

        public static final class Builder {
            private final String mAction;
            private final CharSequence mName;
            private final int mIcon;
            private Bundle mExtras;

            public Builder(String action, CharSequence name, int icon) {
                if (action == null || action.length() == 0) {
                    throw new IllegalArgumentException("You must specify an action");
                }
                mAction = action;
                mName = name;
                mIcon = icon;
            }

            public Builder setExtras(Bundle extras) {
                mExtras = extras;
                return this;
            }

            public CustomAction build() {
                return new CustomAction(mAction, mName, mIcon, mExtras);
            }
        }
    }

    public static final class Builder {
        private final List<CustomAction> mCustomActions = new ArrayList<CustomAction>();
        private int mState = STATE_NONE;
        private long mPosition = PLAYBACK_POSITION_UNKNOWN;
        private long mUpdateTime;
        private float mSpeed;
        private long mBufferedPosition;
        private long mActions;
        private long mActiveItemId = MediaSession.QueueItem.UNKNOWN_ID;
        private CharSequence mErrorMessage;
        private Bundle mExtras;

        public Builder() {}

        public Builder(PlaybackState from) {
            if (from == null) return;
            mState = from.mState;
            mPosition = from.mPosition;
            mBufferedPosition = from.mBufferedPosition;
            mSpeed = from.mSpeed;
            mActions = from.mActions;
            mCustomActions.addAll(from.mCustomActions);
            mErrorMessage = from.mErrorMessage;
            mUpdateTime = from.mUpdateTime;
            mActiveItemId = from.mActiveItemId;
            mExtras = from.mExtras;
        }

        public Builder setState(int state, long position, float playbackSpeed, long updateTime) {
            mState = state;
            mPosition = position;
            mSpeed = playbackSpeed;
            mUpdateTime = updateTime;
            return this;
        }

        public Builder setState(int state, long position, float playbackSpeed) {
            return setState(state, position, playbackSpeed, SystemClock.elapsedRealtime());
        }

        public Builder setActions(long actions) {
            mActions = actions;
            return this;
        }

        public Builder addCustomAction(String action, String name, int icon) {
            return addCustomAction(new CustomAction.Builder(action, name, icon).build());
        }

        public Builder addCustomAction(CustomAction customAction) {
            if (customAction == null) throw new IllegalArgumentException("customAction == null");
            mCustomActions.add(customAction);
            return this;
        }

        public Builder setBufferedPosition(long bufferedPosition) {
            mBufferedPosition = bufferedPosition;
            return this;
        }

        public Builder setActiveQueueItemId(long id) {
            mActiveItemId = id;
            return this;
        }

        public Builder setErrorMessage(CharSequence error) {
            mErrorMessage = error;
            return this;
        }

        public Builder setExtras(Bundle extras) {
            mExtras = extras;
            return this;
        }

        public PlaybackState build() {
            return new PlaybackState(mState, mPosition, mUpdateTime, mSpeed, mBufferedPosition,
                    mActions, mCustomActions, mActiveItemId, mErrorMessage, mExtras);
        }
    }
}
