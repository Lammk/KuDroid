package android.media.session;

import android.app.PendingIntent;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.media.AudioAttributes;
import android.media.MediaDescription;
import android.media.MediaMetadata;
import android.media.Rating;
import android.media.VolumeProvider;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Parcel;
import android.os.Parcelable;
import android.os.Process;
import android.os.ResultReceiver;
import java.util.ArrayList;
import java.util.List;

public final class MediaSession {
    public static final int FLAG_HANDLES_MEDIA_BUTTONS = 1 << 0;
    public static final int FLAG_HANDLES_TRANSPORT_CONTROLS = 1 << 1;

    private final String mPackageName;
    private final String mTag;
    private final Token mToken;
    private final List<ControllerEntry> mControllers = new ArrayList<ControllerEntry>();

    private Callback mCallback;
    private Handler mCallbackHandler;
    private boolean mActive;
    private int mFlags;
    private PlaybackState mPlaybackState;
    private MediaMetadata mMetadata;
    private List<QueueItem> mQueue;
    private CharSequence mQueueTitle;
    private Bundle mExtras;
    private int mRatingType;
    private AudioAttributes mAudioAttributes = new AudioAttributes.Builder()
            .setUsage(AudioAttributes.USAGE_MEDIA).build();
    private VolumeProvider mVolumeProvider;
    private MediaSessionManager.RemoteUserInfo mCurrentControllerInfo;

    private static final class ControllerEntry {
        final MediaController.Callback callback;
        final Handler handler;

        ControllerEntry(MediaController.Callback cb, Handler h) {
            this.callback = cb;
            this.handler = h;
        }

        void post(Runnable action) {
            if (handler != null) handler.post(action);
            else action.run();
        }
    }

    public MediaSession(Context context, String tag) {
        this(context, tag, null);
    }

    public MediaSession(Context context, String tag, Bundle sessionInfo) {
        if (context == null) throw new IllegalArgumentException("context cannot be null");
        if (tag == null || tag.length() == 0) throw new IllegalArgumentException("tag cannot be empty");
        mPackageName = context.getPackageName();
        mTag = tag;
        mToken = new Token(this);
        mCurrentControllerInfo = new MediaSessionManager.RemoteUserInfo(
                mPackageName, Process.myPid(), Process.myUid());
    }

    public void setCallback(Callback callback) {
        setCallback(callback, null);
    }

    public void setCallback(Callback callback, Handler handler) {
        synchronized (this) {
            mCallback = callback;
            mCallbackHandler = handler;
        }
    }

    public void setSessionActivity(PendingIntent pi) {}
    public void setMediaButtonReceiver(PendingIntent mbr) {}
    public void setMediaButtonBroadcastReceiver(ComponentName broadcastReceiver) {}

    public void setFlags(int flags) { mFlags = flags; }
    int getFlags() { return mFlags; }

    public void setPlaybackToLocal(AudioAttributes attributes) {
        if (attributes == null) throw new IllegalArgumentException("Attributes cannot be null for local playback.");
        mVolumeProvider = null;
        mAudioAttributes = attributes;
    }

    public void setPlaybackToRemote(VolumeProvider volumeProvider) {
        if (volumeProvider == null) throw new IllegalArgumentException("volumeProvider may not be null!");
        mVolumeProvider = volumeProvider;
    }

    public void setActive(boolean active) { mActive = active; }
    public boolean isActive() { return mActive; }

    public void sendSessionEvent(final String event, final Bundle extras) {
        if (event == null || event.length() == 0) throw new IllegalArgumentException("event cannot be empty");
        for (final ControllerEntry entry : snapshotControllers()) {
            entry.post(new Runnable() {
                @Override public void run() { entry.callback.onSessionEvent(event, extras); }
            });
        }
    }

    public void release() {
        mActive = false;
        for (final ControllerEntry entry : snapshotControllers()) {
            entry.post(new Runnable() {
                @Override public void run() { entry.callback.onSessionDestroyed(); }
            });
        }
        synchronized (mControllers) {
            mControllers.clear();
        }
    }

    public Token getSessionToken() { return mToken; }

    public MediaController getController() {
        return new MediaController(mToken);
    }

    public void setPlaybackState(final PlaybackState state) {
        mPlaybackState = state;
        for (final ControllerEntry entry : snapshotControllers()) {
            entry.post(new Runnable() {
                @Override public void run() { entry.callback.onPlaybackStateChanged(state); }
            });
        }
    }

    public void setMetadata(final MediaMetadata metadata) {
        mMetadata = metadata;
        for (final ControllerEntry entry : snapshotControllers()) {
            entry.post(new Runnable() {
                @Override public void run() { entry.callback.onMetadataChanged(metadata); }
            });
        }
    }

    public void setQueue(final List<QueueItem> queue) {
        mQueue = queue;
        for (final ControllerEntry entry : snapshotControllers()) {
            entry.post(new Runnable() {
                @Override public void run() { entry.callback.onQueueChanged(queue); }
            });
        }
    }

    public void setQueueTitle(final CharSequence title) {
        mQueueTitle = title;
        for (final ControllerEntry entry : snapshotControllers()) {
            entry.post(new Runnable() {
                @Override public void run() { entry.callback.onQueueTitleChanged(title); }
            });
        }
    }

    public void setRatingType(int type) { mRatingType = type; }

    public void setExtras(final Bundle extras) {
        mExtras = extras;
        for (final ControllerEntry entry : snapshotControllers()) {
            entry.post(new Runnable() {
                @Override public void run() { entry.callback.onExtrasChanged(extras); }
            });
        }
    }

    public MediaSessionManager.RemoteUserInfo getCurrentControllerInfo() {
        return mCurrentControllerInfo;
    }

    String getPackageName() { return mPackageName; }
    PlaybackState getPlaybackState() { return mPlaybackState; }
    MediaMetadata getMetadata() { return mMetadata; }
    List<QueueItem> getQueue() { return mQueue; }
    CharSequence getQueueTitle() { return mQueueTitle; }
    Bundle getExtras() { return mExtras; }
    int getRatingType() { return mRatingType; }
    AudioAttributes getAudioAttributes() { return mAudioAttributes; }
    VolumeProvider getVolumeProvider() { return mVolumeProvider; }

    void registerControllerCallback(MediaController.Callback cb, Handler handler) {
        synchronized (mControllers) {
            for (int i = 0; i < mControllers.size(); i++) {
                if (mControllers.get(i).callback == cb) return;
            }
            mControllers.add(new ControllerEntry(cb, handler));
        }
    }

    void unregisterControllerCallback(MediaController.Callback cb) {
        synchronized (mControllers) {
            for (int i = mControllers.size() - 1; i >= 0; i--) {
                if (mControllers.get(i).callback == cb) {
                    mControllers.remove(i);
                }
            }
        }
    }

    private List<ControllerEntry> snapshotControllers() {
        synchronized (mControllers) {
            return new ArrayList<ControllerEntry>(mControllers);
        }
    }

    void dispatchToCallback(final CallbackAction action) {
        final Callback cb;
        final Handler h;
        synchronized (this) {
            cb = mCallback;
            h = mCallbackHandler;
        }
        if (cb == null) return;
        Runnable r = new Runnable() {
            @Override public void run() { action.run(cb); }
        };
        if (h != null) h.post(r);
        else r.run();
    }

    interface CallbackAction {
        void run(Callback cb);
    }

    public static final class Token implements Parcelable {
        private final MediaSession mSession;

        Token(MediaSession session) {
            mSession = session;
        }

        MediaSession getSession() { return mSession; }

        @Override public int describeContents() { return 0; }
        @Override public void writeToParcel(Parcel dest, int flags) {}

        @Override
        public boolean equals(Object obj) {
            if (this == obj) return true;
            if (!(obj instanceof Token)) return false;
            return mSession == ((Token) obj).mSession;
        }

        @Override
        public int hashCode() {
            return System.identityHashCode(mSession);
        }

        public static final Creator<Token> CREATOR = new Creator<Token>() {
            @Override public Token createFromParcel(Parcel in) { return new Token(null); }
            @Override public Token[] newArray(int size) { return new Token[size]; }
        };
    }

    public static final class QueueItem implements Parcelable {
        public static final int UNKNOWN_ID = -1;

        private final MediaDescription mDescription;
        private final long mId;

        public QueueItem(MediaDescription description, long id) {
            if (description == null) throw new IllegalArgumentException("Description cannot be null.");
            if (id == UNKNOWN_ID) throw new IllegalArgumentException("Id cannot be QueueItem.UNKNOWN_ID");
            mDescription = description;
            mId = id;
        }

        public MediaDescription getDescription() { return mDescription; }
        public long getQueueId() { return mId; }

        @Override public int describeContents() { return 0; }
        @Override public void writeToParcel(Parcel dest, int flags) {}

        public static final Creator<QueueItem> CREATOR = new Creator<QueueItem>() {
            @Override public QueueItem createFromParcel(Parcel in) {
                return new QueueItem(new MediaDescription.Builder().build(), 0L);
            }
            @Override public QueueItem[] newArray(int size) {
                return new QueueItem[size];
            }
        };
    }

    public static abstract class Callback {
        public Callback() {}
        public void onCommand(String command, Bundle args, ResultReceiver cb) {}
        public boolean onMediaButtonEvent(Intent mediaButtonIntent) { return false; }
        public void onPrepare() {}
        public void onPrepareFromMediaId(String mediaId, Bundle extras) {}
        public void onPrepareFromSearch(String query, Bundle extras) {}
        public void onPrepareFromUri(Uri uri, Bundle extras) {}
        public void onPlay() {}
        public void onPlayFromSearch(String query, Bundle extras) {}
        public void onPlayFromMediaId(String mediaId, Bundle extras) {}
        public void onPlayFromUri(Uri uri, Bundle extras) {}
        public void onSkipToQueueItem(long id) {}
        public void onPause() {}
        public void onSkipToNext() {}
        public void onSkipToPrevious() {}
        public void onFastForward() {}
        public void onRewind() {}
        public void onStop() {}
        public void onSeekTo(long pos) {}
        public void onSetRating(Rating rating) {}
        public void onSetPlaybackSpeed(float speed) {}
        public void onCustomAction(String action, Bundle extras) {}
    }
}
