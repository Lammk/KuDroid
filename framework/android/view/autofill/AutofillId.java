package android.view.autofill;

import android.os.Parcel;
import android.os.Parcelable;
import android.view.View;

/** Identifies a view or virtual child for autofill and content capture. */
public final class AutofillId implements Parcelable {
    private static final int FLAG_IS_VIRTUAL_INT = 0x1;
    private static final int FLAG_IS_VIRTUAL_LONG = 0x2;
    private static final int FLAG_HAS_SESSION = 0x4;

    private final int mViewId;
    private final int mFlags;
    private final int mVirtualIntId;
    private final long mVirtualLongId;
    private final int mSessionId;

    public AutofillId() {
        this(0);
    }

    public AutofillId(int id) {
        mViewId = id;
        mFlags = 0;
        mVirtualIntId = -1;
        mVirtualLongId = -1L;
        mSessionId = 0;
    }

    public AutofillId(AutofillId hostId, int virtualChildId) {
        mViewId = hostId != null ? hostId.mViewId : 0;
        mFlags = FLAG_IS_VIRTUAL_INT;
        mVirtualIntId = virtualChildId;
        mVirtualLongId = -1L;
        mSessionId = 0;
    }

    public AutofillId(AutofillId hostId, long virtualChildId, int sessionId) {
        mViewId = hostId != null ? hostId.mViewId : 0;
        mFlags = FLAG_IS_VIRTUAL_LONG | FLAG_HAS_SESSION;
        mVirtualIntId = -1;
        mVirtualLongId = virtualChildId;
        mSessionId = sessionId;
    }

    private AutofillId(Parcel in) {
        mViewId = in.readInt();
        mFlags = in.readInt();
        mVirtualIntId = (mFlags & FLAG_IS_VIRTUAL_INT) != 0 ? in.readInt() : -1;
        mVirtualLongId = (mFlags & FLAG_IS_VIRTUAL_LONG) != 0 ? in.readLong() : -1L;
        mSessionId = (mFlags & FLAG_HAS_SESSION) != 0 ? in.readInt() : 0;
    }

    public static AutofillId create(View host, int virtualId) {
        if (host == null) throw new NullPointerException("host == null");
        return new AutofillId(host.getAutofillId(), virtualId);
    }

    public int getViewId() { return mViewId; }
    public boolean isVirtualInt() { return (mFlags & FLAG_IS_VIRTUAL_INT) != 0; }
    public boolean isVirtualLong() { return (mFlags & FLAG_IS_VIRTUAL_LONG) != 0; }
    public boolean isNonVirtual() { return !isVirtualInt() && !isVirtualLong(); }
    public int getVirtualChildIntId() { return mVirtualIntId; }
    public long getVirtualChildLongId() { return mVirtualLongId; }
    public int getSessionId() { return mSessionId; }

    @Override
    public boolean equals(Object obj) {
        if (this == obj) return true;
        if (!(obj instanceof AutofillId)) return false;
        AutofillId other = (AutofillId) obj;
        return mViewId == other.mViewId
                && mFlags == other.mFlags
                && mVirtualIntId == other.mVirtualIntId
                && mVirtualLongId == other.mVirtualLongId
                && mSessionId == other.mSessionId;
    }

    @Override
    public int hashCode() {
        int result = mViewId;
        result = 31 * result + mFlags;
        result = 31 * result + mVirtualIntId;
        result = 31 * result + (int) (mVirtualLongId ^ (mVirtualLongId >>> 32));
        result = 31 * result + mSessionId;
        return result;
    }

    @Override
    public String toString() {
        if (isVirtualInt()) return mViewId + ":" + mVirtualIntId;
        if (isVirtualLong()) return mViewId + ":" + mVirtualLongId + "@" + mSessionId;
        return Integer.toString(mViewId);
    }

    @Override
    public int describeContents() { return 0; }

    @Override
    public void writeToParcel(Parcel dest, int flags) {
        dest.writeInt(mViewId);
        dest.writeInt(mFlags);
        if (isVirtualInt()) dest.writeInt(mVirtualIntId);
        if (isVirtualLong()) dest.writeLong(mVirtualLongId);
        if ((mFlags & FLAG_HAS_SESSION) != 0) dest.writeInt(mSessionId);
    }

    public static final Parcelable.Creator<AutofillId> CREATOR = new Parcelable.Creator<AutofillId>() {
        @Override
        public AutofillId createFromParcel(Parcel source) {
            return new AutofillId(source);
        }

        @Override
        public AutofillId[] newArray(int size) {
            return new AutofillId[size];
        }
    };
}
