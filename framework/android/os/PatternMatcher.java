package android.os;

/** Simple string pattern matcher supporting literal, prefix, suffix, and glob rules. */
public class PatternMatcher implements Parcelable {
    public static final int PATTERN_LITERAL = 0;
    public static final int PATTERN_PREFIX = 1;
    public static final int PATTERN_SIMPLE_GLOB = 2;
    public static final int PATTERN_ADVANCED_GLOB = 3;
    public static final int PATTERN_SUFFIX = 4;

    private final String mPattern;
    private final int mType;

    public PatternMatcher(String pattern, int type) {
        mPattern = pattern != null ? pattern : "";
        mType = type;
    }

    public PatternMatcher(Parcel src) {
        String p = src.readString();
        mPattern = p != null ? p : "";
        mType = src.readInt();
    }

    public final String getPath() { return mPattern; }
    public final int getType() { return mType; }

    public boolean match(String match) {
        if (match == null) return false;
        switch (mType) {
            case PATTERN_LITERAL:
                return mPattern.equals(match);
            case PATTERN_PREFIX:
                return match.startsWith(mPattern);
            case PATTERN_SUFFIX:
                return match.endsWith(mPattern);
            case PATTERN_SIMPLE_GLOB:
            case PATTERN_ADVANCED_GLOB:
                return simpleGlobMatch(mPattern, match);
            default:
                return false;
        }
    }

    private static boolean simpleGlobMatch(String pattern, String text) {
        if (".*".equals(pattern)) return true;
        StringBuilder regex = new StringBuilder(pattern.length() + 8);
        for (int i = 0; i < pattern.length(); i++) {
            char c = pattern.charAt(i);
            if (c == '.' && i + 1 < pattern.length() && pattern.charAt(i + 1) == '*') {
                regex.append(".*");
                i++;
            } else if (c == '*') {
                regex.append(".*");
            } else if ("\\.[]{}()+?^$|".indexOf(c) >= 0) {
                regex.append('\\').append(c);
            } else {
                regex.append(c);
            }
        }
        return text.matches(regex.toString());
    }

    @Override
    public String toString() {
        return "PatternMatcher{" + mType + ":" + mPattern + "}";
    }

    @Override
    public int describeContents() { return 0; }

    @Override
    public void writeToParcel(Parcel dest, int flags) {
        dest.writeString(mPattern);
        dest.writeInt(mType);
    }

    public static final Creator<PatternMatcher> CREATOR = new Creator<PatternMatcher>() {
        @Override
        public PatternMatcher createFromParcel(Parcel source) {
            return new PatternMatcher(source);
        }

        @Override
        public PatternMatcher[] newArray(int size) {
            return new PatternMatcher[size];
        }
    };
}
