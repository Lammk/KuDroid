package android.media.session;

import android.content.ComponentName;
import java.util.Collections;
import java.util.List;

public final class MediaSessionManager {
    public MediaSessionManager() {}

    public List<MediaController> getActiveSessions(ComponentName notificationListener) {
        return Collections.emptyList();
    }

    public boolean isTrustedForMediaControl(RemoteUserInfo userInfo) {
        return userInfo != null;
    }

    public static final class RemoteUserInfo {
        private final String mPackageName;
        private final int mPid;
        private final int mUid;

        public RemoteUserInfo(String packageName, int pid, int uid) {
            mPackageName = packageName != null ? packageName : "";
            mPid = pid;
            mUid = uid;
        }

        public String getPackageName() { return mPackageName; }
        public int getPid() { return mPid; }
        public int getUid() { return mUid; }

        @Override
        public boolean equals(Object obj) {
            if (this == obj) return true;
            if (!(obj instanceof RemoteUserInfo)) return false;
            RemoteUserInfo other = (RemoteUserInfo) obj;
            return mPid == other.mPid && mUid == other.mUid
                    && mPackageName.equals(other.mPackageName);
        }

        @Override
        public int hashCode() {
            int h = mPackageName.hashCode();
            h = 31 * h + mPid;
            h = 31 * h + mUid;
            return h;
        }
    }
}
