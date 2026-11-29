package android.media.session;

import android.content.Context;
import android.content.Intent;
import android.media.AudioAttributes;
import android.media.MediaMetadata;
import android.media.Rating;
import android.media.VolumeProvider;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.ResultReceiver;
import android.view.KeyEvent;
import java.util.List;

public final class MediaController {
    private final MediaSession.Token mToken;
    private final MediaSession mSession;
    private final TransportControls mTransportControls;

    public MediaController(Context context, MediaSession.Token token) {
        if (context == null) throw new IllegalArgumentException("context must not be null");
        if (token == null) throw new IllegalArgumentException("token must not be null");
        mToken = token;
        mSession = token.getSession();
        mTransportControls = new TransportControls();
    }

    MediaController(MediaSession.Token token) {
        mToken = token;
        mSession = token != null ? token.getSession() : null;
        mTransportControls = new TransportControls();
    }

    public TransportControls getTransportControls() { return mTransportControls; }

    public boolean dispatchMediaButtonEvent(KeyEvent keyEvent) {
        if (keyEvent == null) throw new IllegalArgumentException("KeyEvent may not be null");
        if (mSession == null) return false;
        final Intent intent = new Intent(Intent.ACTION_MEDIA_BUTTON);
        mSession.dispatchToCallback(new MediaSession.CallbackAction() {
            @Override public void run(MediaSession.Callback cb) {
                cb.onMediaButtonEvent(intent);
            }
        });
        return true;
    }

    public PlaybackState getPlaybackState() {
        return mSession != null ? mSession.getPlaybackState() : null;
    }

    public MediaMetadata getMetadata() {
        return mSession != null ? mSession.getMetadata() : null;
    }

    public List<MediaSession.QueueItem> getQueue() {
        return mSession != null ? mSession.getQueue() : null;
    }

    public CharSequence getQueueTitle() {
        return mSession != null ? mSession.getQueueTitle() : null;
    }

    public Bundle getExtras() {
        return mSession != null ? mSession.getExtras() : null;
    }

    public int getRatingType() {
        return mSession != null ? mSession.getRatingType() : Rating.RATING_NONE;
    }

    public long getFlags() {
        return mSession != null ? mSession.getFlags() : 0L;
    }

    public PlaybackInfo getPlaybackInfo() {
        if (mSession == null) {
            return new PlaybackInfo(PlaybackInfo.PLAYBACK_TYPE_LOCAL,
                    VolumeProvider.VOLUME_CONTROL_ABSOLUTE, 15, 15,
                    new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_MEDIA).build(), null);
        }
        VolumeProvider vp = mSession.getVolumeProvider();
        if (vp != null) {
            return new PlaybackInfo(PlaybackInfo.PLAYBACK_TYPE_REMOTE,
                    vp.getVolumeControl(), vp.getMaxVolume(), vp.getCurrentVolume(),
                    mSession.getAudioAttributes(), vp.getVolumeControlId());
        }
        return new PlaybackInfo(PlaybackInfo.PLAYBACK_TYPE_LOCAL,
                VolumeProvider.VOLUME_CONTROL_ABSOLUTE, 15, 15,
                mSession.getAudioAttributes(), null);
    }

    public MediaSession.Token getSessionToken() { return mToken; }

    public void setVolumeTo(int value, int flags) {
        VolumeProvider vp = mSession != null ? mSession.getVolumeProvider() : null;
        if (vp != null) vp.onSetVolumeTo(value);
    }

    public void adjustVolume(int direction, int flags) {
        VolumeProvider vp = mSession != null ? mSession.getVolumeProvider() : null;
        if (vp != null) vp.onAdjustVolume(direction);
    }

    public void registerCallback(Callback callback) {
        registerCallback(callback, null);
    }

    public void registerCallback(Callback callback, Handler handler) {
        if (callback == null) throw new IllegalArgumentException("callback must not be null");
        if (mSession != null) mSession.registerControllerCallback(callback, handler);
    }

    public void unregisterCallback(Callback callback) {
        if (callback == null) throw new IllegalArgumentException("callback must not be null");
        if (mSession != null) mSession.unregisterControllerCallback(callback);
    }

    public void sendCommand(final String command, final Bundle args, final ResultReceiver cb) {
        if (command == null || command.length() == 0) {
            throw new IllegalArgumentException("command cannot be empty");
        }
        if (mSession != null) {
            mSession.dispatchToCallback(new MediaSession.CallbackAction() {
                @Override public void run(MediaSession.Callback callback) {
                    callback.onCommand(command, args, cb);
                }
            });
        }
    }

    public String getPackageName() {
        return mSession != null ? mSession.getPackageName() : "";
    }

    public static abstract class Callback {
        public Callback() {}
        public void onSessionDestroyed() {}
        public void onSessionEvent(String event, Bundle extras) {}
        public void onPlaybackStateChanged(PlaybackState state) {}
        public void onMetadataChanged(MediaMetadata metadata) {}
        public void onQueueChanged(List<MediaSession.QueueItem> queue) {}
        public void onQueueTitleChanged(CharSequence title) {}
        public void onExtrasChanged(Bundle extras) {}
        public void onAudioInfoChanged(PlaybackInfo info) {}
    }

    public static final class PlaybackInfo {
        public static final int PLAYBACK_TYPE_LOCAL = 1;
        public static final int PLAYBACK_TYPE_REMOTE = 2;

        private final int mPlaybackType;
        private final int mVolumeControl;
        private final int mMaxVolume;
        private final int mCurrentVolume;
        private final AudioAttributes mAudioAttrs;
        private final String mVolumeControlId;

        PlaybackInfo(int playbackType, int volumeControl, int maxVolume, int currentVolume,
                AudioAttributes attrs, String volumeControlId) {
            mPlaybackType = playbackType;
            mVolumeControl = volumeControl;
            mMaxVolume = maxVolume;
            mCurrentVolume = currentVolume;
            mAudioAttrs = attrs;
            mVolumeControlId = volumeControlId;
        }

        public int getPlaybackType() { return mPlaybackType; }
        public int getVolumeControl() { return mVolumeControl; }
        public int getMaxVolume() { return mMaxVolume; }
        public int getCurrentVolume() { return mCurrentVolume; }
        public AudioAttributes getAudioAttributes() { return mAudioAttrs; }
        public String getVolumeControlId() { return mVolumeControlId; }
    }

    public final class TransportControls {
        TransportControls() {}

        public void prepare() {
            if (mSession != null) mSession.dispatchToCallback(new MediaSession.CallbackAction() {
                @Override public void run(MediaSession.Callback cb) { cb.onPrepare(); }
            });
        }

        public void prepareFromMediaId(final String mediaId, final Bundle extras) {
            if (mSession != null) mSession.dispatchToCallback(new MediaSession.CallbackAction() {
                @Override public void run(MediaSession.Callback cb) { cb.onPrepareFromMediaId(mediaId, extras); }
            });
        }

        public void prepareFromSearch(final String query, final Bundle extras) {
            if (mSession != null) mSession.dispatchToCallback(new MediaSession.CallbackAction() {
                @Override public void run(MediaSession.Callback cb) { cb.onPrepareFromSearch(query, extras); }
            });
        }

        public void prepareFromUri(final Uri uri, final Bundle extras) {
            if (mSession != null) mSession.dispatchToCallback(new MediaSession.CallbackAction() {
                @Override public void run(MediaSession.Callback cb) { cb.onPrepareFromUri(uri, extras); }
            });
        }

        public void play() {
            if (mSession != null) mSession.dispatchToCallback(new MediaSession.CallbackAction() {
                @Override public void run(MediaSession.Callback cb) { cb.onPlay(); }
            });
        }

        public void playFromMediaId(final String mediaId, final Bundle extras) {
            if (mSession != null) mSession.dispatchToCallback(new MediaSession.CallbackAction() {
                @Override public void run(MediaSession.Callback cb) { cb.onPlayFromMediaId(mediaId, extras); }
            });
        }

        public void playFromSearch(final String query, final Bundle extras) {
            if (mSession != null) mSession.dispatchToCallback(new MediaSession.CallbackAction() {
                @Override public void run(MediaSession.Callback cb) { cb.onPlayFromSearch(query, extras); }
            });
        }

        public void playFromUri(final Uri uri, final Bundle extras) {
            if (mSession != null) mSession.dispatchToCallback(new MediaSession.CallbackAction() {
                @Override public void run(MediaSession.Callback cb) { cb.onPlayFromUri(uri, extras); }
            });
        }

        public void skipToQueueItem(final long id) {
            if (mSession != null) mSession.dispatchToCallback(new MediaSession.CallbackAction() {
                @Override public void run(MediaSession.Callback cb) { cb.onSkipToQueueItem(id); }
            });
        }

        public void pause() {
            if (mSession != null) mSession.dispatchToCallback(new MediaSession.CallbackAction() {
                @Override public void run(MediaSession.Callback cb) { cb.onPause(); }
            });
        }

        public void stop() {
            if (mSession != null) mSession.dispatchToCallback(new MediaSession.CallbackAction() {
                @Override public void run(MediaSession.Callback cb) { cb.onStop(); }
            });
        }

        public void seekTo(final long pos) {
            if (mSession != null) mSession.dispatchToCallback(new MediaSession.CallbackAction() {
                @Override public void run(MediaSession.Callback cb) { cb.onSeekTo(pos); }
            });
        }

        public void fastForward() {
            if (mSession != null) mSession.dispatchToCallback(new MediaSession.CallbackAction() {
                @Override public void run(MediaSession.Callback cb) { cb.onFastForward(); }
            });
        }

        public void skipToNext() {
            if (mSession != null) mSession.dispatchToCallback(new MediaSession.CallbackAction() {
                @Override public void run(MediaSession.Callback cb) { cb.onSkipToNext(); }
            });
        }

        public void rewind() {
            if (mSession != null) mSession.dispatchToCallback(new MediaSession.CallbackAction() {
                @Override public void run(MediaSession.Callback cb) { cb.onRewind(); }
            });
        }

        public void skipToPrevious() {
            if (mSession != null) mSession.dispatchToCallback(new MediaSession.CallbackAction() {
                @Override public void run(MediaSession.Callback cb) { cb.onSkipToPrevious(); }
            });
        }

        public void setRating(final Rating rating) {
            if (mSession != null) mSession.dispatchToCallback(new MediaSession.CallbackAction() {
                @Override public void run(MediaSession.Callback cb) { cb.onSetRating(rating); }
            });
        }

        public void setPlaybackSpeed(final float speed) {
            if (mSession != null) mSession.dispatchToCallback(new MediaSession.CallbackAction() {
                @Override public void run(MediaSession.Callback cb) { cb.onSetPlaybackSpeed(speed); }
            });
        }

        public void sendCustomAction(final PlaybackState.CustomAction customAction, final Bundle args) {
            if (customAction == null) throw new IllegalArgumentException("CustomAction cannot be null.");
            sendCustomAction(customAction.getAction(), args);
        }

        public void sendCustomAction(final String action, final Bundle args) {
            if (action == null || action.length() == 0) {
                throw new IllegalArgumentException("CustomAction cannot be empty.");
            }
            if (mSession != null) mSession.dispatchToCallback(new MediaSession.CallbackAction() {
                @Override public void run(MediaSession.Callback cb) { cb.onCustomAction(action, args); }
            });
        }
    }
}
