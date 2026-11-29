package android.text;

public class TextUtils {
    /** Writes/reads a CharSequence as its text; spans are not carried. */
    public static final android.os.Parcelable.Creator<CharSequence> CHAR_SEQUENCE_CREATOR =
            new android.os.Parcelable.Creator<CharSequence>() {
                @Override
                public CharSequence createFromParcel(android.os.Parcel p) {
                    return p.readString();
                }

                @Override
                public CharSequence[] newArray(int size) {
                    return new CharSequence[size];
                }
            };

    public static void writeToParcel(CharSequence cs, android.os.Parcel p, int flags) {
        p.writeString(cs != null ? cs.toString() : null);
    }

    public enum TruncateAt {
        START,
        MIDDLE,
        END,
        MARQUEE,
        END_SMALL
    }

    /** View.LAYOUT_DIRECTION_RTL (1) for right-to-left scripts, else LTR (0). */
    public static int getLayoutDirectionFromLocale(java.util.Locale locale) {
        if (locale == null) return 0;
        final String language = locale.getLanguage();
        switch (language) {
            case "ar": case "fa": case "he": case "iw": case "ur": case "yi":
            case "ps": case "sd": case "ug": case "dv": case "ckb":
                return 1;
            default:
                return 0;
        }
    }

    public static boolean isEmpty(CharSequence str) {
        return str == null || str.length() == 0;
    }

    public static boolean equals(CharSequence a, CharSequence b) {
        if (a == b) return true;
        int length;
        if (a != null && b != null && (length = a.length()) == b.length()) {
            if (a instanceof String && b instanceof String) {
                return a.equals(b);
            } else {
                for (int i = 0; i < length; i++) {
                    if (a.charAt(i) != b.charAt(i)) return false;
                }
                return true;
            }
        }
        return false;
    }

    public static CharSequence concat(CharSequence... pieces) {
        if (pieces.length == 0) return "";
        if (pieces.length == 1) return pieces[0];
        StringBuilder sb = new StringBuilder();
        for (CharSequence piece : pieces) {
            if (piece != null) sb.append(piece);
        }
        return sb.toString();
    }

    public static String join(CharSequence delimiter, Object[] tokens) {
        if (tokens == null || tokens.length == 0) return "";
        StringBuilder sb = new StringBuilder();
        boolean first = true;
        for (Object token : tokens) {
            if (first) first = false;
            else sb.append(delimiter);
            sb.append(token);
        }
        return sb.toString();
    }

    public static String join(CharSequence delimiter, Iterable tokens) {
        if (tokens == null) return "";
        StringBuilder sb = new StringBuilder();
        boolean first = true;
        for (Object token : tokens) {
            if (first) first = false;
            else sb.append(delimiter);
            sb.append(token);
        }
        return sb.toString();
    }

    public static int indexOf(CharSequence s, char ch, int start, int end) {
        if (s == null) return -1;
        for (int i = start; i < end && i < s.length(); i++) {
            if (s.charAt(i) == ch) return i;
        }
        return -1;
    }

    /** Copies s[start, end) into dest at destoff. */
    public static void getChars(CharSequence s, int start, int end, char[] dest, int destoff) {
        if (s instanceof String) {
            ((String) s).getChars(start, end, dest, destoff);
        } else if (s instanceof GetChars) {
            ((GetChars) s).getChars(start, end, dest, destoff);
        } else {
            for (int i = start; i < end; i++) dest[destoff++] = s.charAt(i);
        }
    }

    public static final int CAP_MODE_CHARACTERS = 0x00001000;
    public static final int CAP_MODE_WORDS = 0x00002000;
    public static final int CAP_MODE_SENTENCES = 0x00004000;

    /** Capitalization the keyboard should apply at |off|, limited to |reqModes|. */
    public static int getCapsMode(CharSequence cs, int off, int reqModes) {
        if (off < 0) return 0;
        int mode = 0;
        if ((reqModes & CAP_MODE_CHARACTERS) != 0) mode |= CAP_MODE_CHARACTERS;
        if ((reqModes & (CAP_MODE_WORDS | CAP_MODE_SENTENCES)) == 0) return mode;
        // Step back over opening quotes and brackets.
        int i = off;
        while (i > 0) {
            final char c = cs.charAt(i - 1);
            if (c != '"' && c != '\'' && Character.getType(c) != Character.START_PUNCTUATION) break;
            i--;
        }
        int j = i;
        while (j > 0 && (cs.charAt(j - 1) == ' ' || cs.charAt(j - 1) == '\t')) j--;
        if (j == 0 || cs.charAt(j - 1) == '\n') return mode | CAP_MODE_WORDS | CAP_MODE_SENTENCES;
        if ((reqModes & CAP_MODE_SENTENCES) == 0) {
            return i != j ? mode | CAP_MODE_WORDS : mode;
        }
        if (i == j) return mode;
        // After spaces: a word starts; a sentence starts when the text before ends with . ? !
        mode |= CAP_MODE_WORDS & reqModes;
        int k = j;
        while (k > 0) {
            final char c = cs.charAt(k - 1);
            if (c != '"' && c != '\'' && Character.getType(c) != Character.END_PUNCTUATION) break;
            k--;
        }
        if (k > 0) {
            final char c = cs.charAt(k - 1);
            if (c == '.' || c == '?' || c == '!') {
                // "e.g." style abbreviations: a period after a single letter that follows a period.
                if (c == '.') {
                    for (int m = k - 2; m >= 0; m--) {
                        final char p = cs.charAt(m);
                        if (p == '.') return mode;
                        if (!Character.isLetter(p)) break;
                    }
                }
                return mode | CAP_MODE_SENTENCES;
            }
        }
        return mode;
    }
}
