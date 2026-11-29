package android.content;

import android.net.Uri;
import android.os.Parcel;
import android.os.Parcelable;
import android.os.PatternMatcher;
import android.util.AndroidException;
import java.util.ArrayList;
import java.util.Iterator;
import java.util.List;
import java.util.Set;

public class IntentFilter implements Parcelable {
    public static final int SYSTEM_HIGH_PRIORITY = 1000;
    public static final int SYSTEM_LOW_PRIORITY = -1000;

    public static final int MATCH_CATEGORY_MASK = 0xfff0000;
    public static final int MATCH_ADJUSTMENT_MASK = 0x000ffff;
    public static final int MATCH_ADJUSTMENT_NORMAL = 0x8000;
    public static final int MATCH_CATEGORY_EMPTY = 0x0100000;
    public static final int MATCH_CATEGORY_SCHEME = 0x0200000;
    public static final int MATCH_CATEGORY_HOST = 0x0300000;
    public static final int MATCH_CATEGORY_PORT = 0x0400000;
    public static final int MATCH_CATEGORY_PATH = 0x0500000;
    public static final int MATCH_CATEGORY_SCHEME_SPECIFIC_PART = 0x0580000;
    public static final int MATCH_CATEGORY_TYPE = 0x0600000;

    public static final int NO_MATCH_TYPE = -1;
    public static final int NO_MATCH_DATA = -2;
    public static final int NO_MATCH_ACTION = -3;
    public static final int NO_MATCH_CATEGORY = -4;

    public static class MalformedMimeTypeException extends AndroidException {
        public MalformedMimeTypeException() {}
        public MalformedMimeTypeException(String name) { super(name); }
    }

    public static final class AuthorityEntry {
        private final String mOrigHost;
        private final String mHost;
        private final boolean mWild;
        private final int mPort;

        public AuthorityEntry(String host, String port) {
            mOrigHost = host != null ? host : "";
            mWild = mOrigHost.length() > 0 && mOrigHost.charAt(0) == '*';
            mHost = mWild ? mOrigHost.substring(1).intern() : mOrigHost.intern();
            mPort = (port != null && port.length() > 0) ? Integer.parseInt(port) : -1;
        }

        public String getHost() { return mOrigHost; }
        public int getPort() { return mPort; }

        public int match(Uri data) {
            if (data == null) return NO_MATCH_DATA;
            String host = data.getHost();
            if (host == null) return NO_MATCH_DATA;
            if (mWild) {
                if (host.length() < mHost.length()) return NO_MATCH_DATA;
                host = host.substring(host.length() - mHost.length());
            }
            if (host.compareToIgnoreCase(mHost) != 0) return NO_MATCH_DATA;
            if (mPort >= 0) {
                if (mPort != data.getPort()) return NO_MATCH_DATA;
                return MATCH_CATEGORY_PORT;
            }
            return MATCH_CATEGORY_HOST;
        }
    }

    private int mPriority;
    private final List<String> mActions = new ArrayList<String>();
    private final List<String> mCategories = new ArrayList<String>();
    private final List<String> mDataSchemes = new ArrayList<String>();
    private final List<PatternMatcher> mDataSchemeSpecificParts = new ArrayList<PatternMatcher>();
    private final List<AuthorityEntry> mDataAuthorities = new ArrayList<AuthorityEntry>();
    private final List<PatternMatcher> mDataPaths = new ArrayList<PatternMatcher>();
    private final List<String> mDataTypes = new ArrayList<String>();

    public IntentFilter() {}

    public IntentFilter(String action) {
        addAction(action);
    }

    public IntentFilter(String action, String dataType) throws MalformedMimeTypeException {
        addAction(action);
        addDataType(dataType);
    }

    public IntentFilter(IntentFilter other) {
        if (other != null) {
            mPriority = other.mPriority;
            mActions.addAll(other.mActions);
            mCategories.addAll(other.mCategories);
            mDataSchemes.addAll(other.mDataSchemes);
            mDataSchemeSpecificParts.addAll(other.mDataSchemeSpecificParts);
            mDataAuthorities.addAll(other.mDataAuthorities);
            mDataPaths.addAll(other.mDataPaths);
            mDataTypes.addAll(other.mDataTypes);
        }
    }

    public static IntentFilter create(String action, String dataType) {
        try {
            return new IntentFilter(action, dataType);
        } catch (MalformedMimeTypeException e) {
            throw new RuntimeException("Bad MIME type", e);
        }
    }

    public final void setPriority(int priority) { mPriority = priority; }
    public final int getPriority() { return mPriority; }

    public final void addAction(String action) {
        if (action != null && !mActions.contains(action)) mActions.add(action.intern());
    }

    public final int countActions() { return mActions.size(); }
    public final String getAction(int index) { return mActions.get(index); }
    public final boolean hasAction(String action) { return action != null && mActions.contains(action); }
    public final boolean matchAction(String action) { return hasAction(action); }
    public final Iterator<String> actionsIterator() { return mActions.iterator(); }

    public final void addDataType(String type) throws MalformedMimeTypeException {
        if (type == null) throw new MalformedMimeTypeException("null");
        int slash = type.indexOf('/');
        if (slash <= 0 || type.length() < slash + 2) {
            throw new MalformedMimeTypeException(type);
        }
        String normalized = type.toLowerCase();
        if ("*/*".equals(normalized)) normalized = "*";
        else if (normalized.endsWith("/*")) normalized = normalized.substring(0, slash);
        if (!mDataTypes.contains(normalized)) mDataTypes.add(normalized);
    }

    public final boolean hasDataType(String type) {
        if (type == null || mDataTypes.isEmpty()) return false;
        String lower = type.toLowerCase();
        int slash = lower.indexOf('/');
        String base = slash > 0 ? lower.substring(0, slash) : lower;
        for (int i = 0; i < mDataTypes.size(); i++) {
            String t = mDataTypes.get(i);
            if ("*".equals(t) || t.equals(lower) || t.equals(base)) return true;
        }
        return false;
    }

    public final int countDataTypes() { return mDataTypes.size(); }
    public final String getDataType(int index) {
        String t = mDataTypes.get(index);
        return t.indexOf('/') < 0 ? (t + "/*") : t;
    }
    public final Iterator<String> typesIterator() { return mDataTypes.iterator(); }

    public final void addDataScheme(String scheme) {
        if (scheme != null) {
            String lower = scheme.toLowerCase().intern();
            if (!mDataSchemes.contains(lower)) mDataSchemes.add(lower);
        }
    }

    public final int countDataSchemes() { return mDataSchemes.size(); }
    public final String getDataScheme(int index) { return mDataSchemes.get(index); }
    public final boolean hasDataScheme(String scheme) {
        return scheme != null && mDataSchemes.contains(scheme.toLowerCase());
    }
    public final Iterator<String> schemesIterator() { return mDataSchemes.iterator(); }

    public final void addDataSchemeSpecificPart(String ssp, int type) {
        addDataSchemeSpecificPart(new PatternMatcher(ssp, type));
    }

    public final void addDataSchemeSpecificPart(PatternMatcher ssp) {
        if (ssp != null) mDataSchemeSpecificParts.add(ssp);
    }

    public final int countDataSchemeSpecificParts() { return mDataSchemeSpecificParts.size(); }
    public final PatternMatcher getDataSchemeSpecificPart(int index) { return mDataSchemeSpecificParts.get(index); }
    public final Iterator<PatternMatcher> schemeSpecificPartsIterator() { return mDataSchemeSpecificParts.iterator(); }

    public final void addDataAuthority(String host, String port) {
        if (host != null) addDataAuthority(new AuthorityEntry(host.intern(), port));
    }

    public final void addDataAuthority(AuthorityEntry ent) {
        if (ent != null) mDataAuthorities.add(ent);
    }

    public final int countDataAuthorities() { return mDataAuthorities.size(); }
    public final AuthorityEntry getDataAuthority(int index) { return mDataAuthorities.get(index); }
    public final Iterator<AuthorityEntry> authoritiesIterator() { return mDataAuthorities.iterator(); }

    public final void addDataPath(String path, int type) {
        addDataPath(new PatternMatcher(path != null ? path.intern() : "", type));
    }

    public final void addDataPath(PatternMatcher path) {
        if (path != null) mDataPaths.add(path);
    }

    public final int countDataPaths() { return mDataPaths.size(); }
    public final PatternMatcher getDataPath(int index) { return mDataPaths.get(index); }
    public final Iterator<PatternMatcher> pathsIterator() { return mDataPaths.iterator(); }

    public final void addCategory(String category) {
        if (category != null && !mCategories.contains(category)) mCategories.add(category.intern());
    }

    public final int countCategories() { return mCategories.size(); }
    public final String getCategory(int index) { return mCategories.get(index); }
    public final boolean hasCategory(String category) {
        return category != null && mCategories.contains(category);
    }
    public final Iterator<String> categoriesIterator() { return mCategories.iterator(); }

    public final String matchCategories(Set<String> categories) {
        if (categories == null) return null;
        for (String c : categories) {
            if (!mCategories.contains(c)) return c;
        }
        return null;
    }

    @Override
    public int describeContents() { return 0; }

    @Override
    public void writeToParcel(Parcel dest, int flags) {
        dest.writeInt(mPriority);
        dest.writeInt(mActions.size());
        for (int i = 0; i < mActions.size(); i++) dest.writeString(mActions.get(i));
        dest.writeInt(mCategories.size());
        for (int i = 0; i < mCategories.size(); i++) dest.writeString(mCategories.get(i));
        dest.writeInt(mDataSchemes.size());
        for (int i = 0; i < mDataSchemes.size(); i++) dest.writeString(mDataSchemes.get(i));
    }

    public static final Creator<IntentFilter> CREATOR = new Creator<IntentFilter>() {
        @Override
        public IntentFilter createFromParcel(Parcel source) {
            IntentFilter f = new IntentFilter();
            f.mPriority = source.readInt();
            int na = source.readInt();
            for (int i = 0; i < na; i++) f.addAction(source.readString());
            int nc = source.readInt();
            for (int i = 0; i < nc; i++) f.addCategory(source.readString());
            int ns = source.readInt();
            for (int i = 0; i < ns; i++) f.addDataScheme(source.readString());
            return f;
        }

        @Override
        public IntentFilter[] newArray(int size) {
            return new IntentFilter[size];
        }
    };
}
