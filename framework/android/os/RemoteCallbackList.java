package android.os;

import java.util.LinkedHashMap;

public class RemoteCallbackList<E extends IInterface> {
    private final LinkedHashMap<Object, CallbackEntry> mCallbacks =
            new LinkedHashMap<Object, CallbackEntry>();
    private Object[] mActiveBroadcast;
    private int mBroadcastCount = -1;
    private boolean mKilled = false;

    private final class CallbackEntry {
        final E callback;
        final Object cookie;

        CallbackEntry(E callback, Object cookie) {
            this.callback = callback;
            this.cookie = cookie;
        }
    }

    public boolean register(E callback) {
        return register(callback, null);
    }

    public boolean register(E callback, Object cookie) {
        synchronized (mCallbacks) {
            if (mKilled || callback == null) return false;
            IBinder binder = callback.asBinder();
            Object key = binder != null ? (Object) binder : callback;
            mCallbacks.put(key, new CallbackEntry(callback, cookie));
            return true;
        }
    }

    public boolean unregister(E callback) {
        synchronized (mCallbacks) {
            if (callback == null) return false;
            IBinder binder = callback.asBinder();
            Object key = binder != null ? (Object) binder : callback;
            return mCallbacks.remove(key) != null;
        }
    }

    public void kill() {
        synchronized (mCallbacks) {
            mCallbacks.clear();
            mKilled = true;
        }
    }

    public void onCallbackDied(E callback) {}

    public void onCallbackDied(E callback, Object cookie) {
        onCallbackDied(callback);
    }

    public int beginBroadcast() {
        synchronized (mCallbacks) {
            if (mBroadcastCount > 0) {
                throw new IllegalStateException("beginBroadcast() called while already in a broadcast");
            }
            int count = mCallbacks.size();
            mBroadcastCount = count;
            if (count <= 0) return 0;
            Object[] active = mActiveBroadcast;
            if (active == null || active.length < count) {
                mActiveBroadcast = active = new Object[count];
            }
            int i = 0;
            for (CallbackEntry entry : mCallbacks.values()) {
                active[i++] = entry;
            }
            return count;
        }
    }

    @SuppressWarnings("unchecked")
    public E getBroadcastItem(int index) {
        return ((CallbackEntry) mActiveBroadcast[index]).callback;
    }

    @SuppressWarnings("unchecked")
    public Object getBroadcastCookie(int index) {
        return ((CallbackEntry) mActiveBroadcast[index]).cookie;
    }

    public void finishBroadcast() {
        synchronized (mCallbacks) {
            if (mBroadcastCount < 0) {
                throw new IllegalStateException("finishBroadcast() called outside of a broadcast");
            }
            Object[] active = mActiveBroadcast;
            if (active != null) {
                for (int i = 0; i < mBroadcastCount; i++) {
                    active[i] = null;
                }
            }
            mBroadcastCount = -1;
        }
    }

    public int getRegisteredCallbackCount() {
        synchronized (mCallbacks) {
            return mKilled ? 0 : mCallbacks.size();
        }
    }

    public E getRegisteredCallbackItem(int index) {
        synchronized (mCallbacks) {
            if (mKilled) return null;
            int i = 0;
            for (CallbackEntry entry : mCallbacks.values()) {
                if (i++ == index) return entry.callback;
            }
            throw new IndexOutOfBoundsException("index=" + index);
        }
    }

    public Object getRegisteredCallbackCookie(int index) {
        synchronized (mCallbacks) {
            if (mKilled) return null;
            int i = 0;
            for (CallbackEntry entry : mCallbacks.values()) {
                if (i++ == index) return entry.cookie;
            }
            throw new IndexOutOfBoundsException("index=" + index);
        }
    }
}
