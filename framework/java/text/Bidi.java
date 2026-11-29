package java.text;

/**
 * Bidirectional text levels following the Unicode Bidirectional Algorithm (UAX #9)
 * paragraph, explicit-embedding, weak, neutral and implicit rules. Isolates are treated as
 * neutral characters and embedding controls are honoured.
 */
public final class Bidi {
    public static final int DIRECTION_LEFT_TO_RIGHT = 0;
    public static final int DIRECTION_RIGHT_TO_LEFT = 1;
    public static final int DIRECTION_DEFAULT_LEFT_TO_RIGHT = -2;
    public static final int DIRECTION_DEFAULT_RIGHT_TO_LEFT = -1;

    // Bidi classes, matching java.lang.Character DIRECTIONALITY_* values.
    private static final int L = 0, R = 1, AL = 2, EN = 3, ES = 4, ET = 5, AN = 6, CS = 7, NSM = 8,
            BN = 9, B = 10, S = 11, WS = 12, ON = 13, LRE = 14, LRO = 15, RLE = 16, RLO = 17,
            PDF = 18, LRI = 19, RLI = 20, FSI = 21, PDI = 22;
    private static final int MAX_DEPTH = 125;

    private final int mLength;
    private final int mBaseLevel;
    private final byte[] mLevels;
    // Runs: start offsets and levels; mRunStarts has one extra entry equal to mLength.
    private int[] mRunStarts;
    private byte[] mRunLevels;

    public Bidi(String paragraph, int flags) {
        this(paragraph == null ? null : paragraph.toCharArray(), 0, null, 0,
                paragraph == null ? 0 : paragraph.length(), flags);
    }

    public Bidi(char[] text, int textStart, byte[] embeddings, int embStart, int paragraphLength, int flags) {
        if (text == null) throw new IllegalArgumentException("text is null");
        if (paragraphLength < 0) throw new IllegalArgumentException("bad length: " + paragraphLength);
        if (textStart < 0 || paragraphLength > text.length - textStart) {
            throw new IllegalArgumentException("bad range: " + textStart + " length: " + paragraphLength
                    + " for text of length: " + text.length);
        }
        if (embeddings != null && (embStart < 0 || paragraphLength > embeddings.length - embStart)) {
            throw new IllegalArgumentException("bad range: " + embStart + " length: " + paragraphLength
                    + " for embeddings of length: " + embeddings.length);
        }
        mLength = paragraphLength;
        final int[] classes = new int[paragraphLength];
        for (int i = 0; i < paragraphLength; ) {
            final char c = text[textStart + i];
            if (Character.isHighSurrogate(c) && i + 1 < paragraphLength
                    && Character.isLowSurrogate(text[textStart + i + 1])) {
                final int cls = TextProperties.bidi(Character.toCodePoint(c, text[textStart + i + 1]));
                classes[i] = cls;
                classes[i + 1] = BN;
                i += 2;
            } else {
                classes[i++] = TextProperties.bidi(c);
            }
        }
        mBaseLevel = baseLevel(classes, flags);
        mLevels = resolve(classes, embeddings, embStart);
        buildRuns();
    }

    private Bidi(int length, int baseLevel, byte[] levels) {
        mLength = length;
        mBaseLevel = baseLevel;
        mLevels = levels;
        buildRuns();
    }

    private static int baseLevel(int[] classes, int flags) {
        if (flags == DIRECTION_LEFT_TO_RIGHT) return 0;
        if (flags == DIRECTION_RIGHT_TO_LEFT) return 1;
        // P2/P3: first strong character outside isolates.
        int isolate = 0;
        for (int cls : classes) {
            if (cls == LRI || cls == RLI || cls == FSI) {
                isolate++;
            } else if (cls == PDI) {
                if (isolate > 0) isolate--;
            } else if (cls == B) {
                break;
            } else if (isolate == 0) {
                if (cls == L) return 0;
                if (cls == R || cls == AL) return 1;
            }
        }
        return flags == DIRECTION_DEFAULT_RIGHT_TO_LEFT ? 1 : 0;
    }

    private byte[] resolve(int[] cls, byte[] embeddings, int embStart) {
        final int n = cls.length;
        final byte[] levels = new byte[n];
        final int[] types = cls.clone();
        // X1-X8: explicit embeddings and overrides.
        final int[] stackLevel = new int[MAX_DEPTH + 2];
        final int[] stackOverride = new int[MAX_DEPTH + 2];
        int depth = 0;
        stackLevel[0] = mBaseLevel;
        stackOverride[0] = ON;
        int overflow = 0;
        for (int i = 0; i < n; i++) {
            final int t = cls[i];
            final int current = stackLevel[depth];
            if (t == RLE || t == LRE || t == RLO || t == LRO) {
                final boolean rtl = t == RLE || t == RLO;
                final int next = rtl ? (current + 1) | 1 : (current + 2) & ~1;
                if (next <= MAX_DEPTH && overflow == 0) {
                    depth++;
                    stackLevel[depth] = next;
                    stackOverride[depth] = t == RLO ? R : t == LRO ? L : ON;
                } else {
                    overflow++;
                }
                levels[i] = (byte) current;
                types[i] = BN;
                continue;
            }
            if (t == PDF) {
                if (overflow > 0) overflow--;
                else if (depth > 0) depth--;
                levels[i] = (byte) current;
                types[i] = BN;
                continue;
            }
            if (t == B) {
                levels[i] = (byte) mBaseLevel;
                continue;
            }
            levels[i] = (byte) current;
            if (embeddings != null) {
                final int e = embeddings[embStart + i];
                if (e < 0) {
                    levels[i] = (byte) Math.min(MAX_DEPTH, -e);
                    types[i] = (levels[i] & 1) == 0 ? L : R;
                    continue;
                }
                if (e > 0) levels[i] = (byte) Math.min(MAX_DEPTH, e);
            }
            if (stackOverride[depth] != ON && t != BN) types[i] = stackOverride[depth];
            if (t == LRI || t == RLI || t == FSI || t == PDI) types[i] = ON;
        }
        // W1-W7, N1-N2 and I1-I2 per level run.
        int start = 0;
        while (start < n) {
            int end = start + 1;
            while (end < n && levels[end] == levels[start]) end++;
            resolveRun(types, levels, start, end);
            start = end;
        }
        // L1: trailing whitespace and separators return to the paragraph level.
        for (int i = n - 1, trailing = 1; i >= 0; i--) {
            final int t = cls[i];
            if (t == S || t == B) {
                levels[i] = (byte) mBaseLevel;
                trailing = 1;
                for (int k = i - 1; k >= 0; k--) {
                    final int w = cls[k];
                    if (w == WS || w == BN || (w >= LRE && w <= PDI)) levels[k] = (byte) mBaseLevel;
                    else break;
                }
            } else if (trailing == 1 && (t == WS || t == BN || (t >= LRE && t <= PDI))) {
                levels[i] = (byte) mBaseLevel;
            } else {
                trailing = 0;
            }
        }
        return levels;
    }

    private void resolveRun(int[] types, byte[] levels, int start, int end) {
        final int level = levels[start];
        final int sos = ((Math.max(level, start > 0 ? levels[start - 1] : mBaseLevel)) & 1) == 0 ? L : R;
        final int eos = ((Math.max(level, end < levels.length ? levels[end] : mBaseLevel)) & 1) == 0 ? L : R;
        // W1: NSM takes the type of the previous character.
        int prev = sos;
        for (int i = start; i < end; i++) {
            if (types[i] == BN) continue;
            if (types[i] == NSM) types[i] = prev;
            prev = types[i];
        }
        // W2: EN after AL becomes AN. W3: AL becomes R.
        int strong = sos;
        for (int i = start; i < end; i++) {
            final int t = types[i];
            if (t == L || t == R || t == AL) strong = t;
            else if (t == EN && strong == AL) types[i] = AN;
        }
        for (int i = start; i < end; i++) if (types[i] == AL) types[i] = R;
        // W4: single separators between numbers.
        for (int i = start + 1; i < end - 1; i++) {
            final int t = types[i];
            if (t == ES && types[i - 1] == EN && types[i + 1] == EN) types[i] = EN;
            else if (t == CS && types[i - 1] == EN && types[i + 1] == EN) types[i] = EN;
            else if (t == CS && types[i - 1] == AN && types[i + 1] == AN) types[i] = AN;
        }
        // W5: terminators adjacent to European numbers.
        for (int i = start; i < end; i++) {
            if (types[i] != ET) continue;
            int k = i;
            while (k < end && types[k] == ET) k++;
            final boolean adjacent = (i > start && types[i - 1] == EN) || (k < end && types[k] == EN);
            if (adjacent) for (int j = i; j < k; j++) types[j] = EN;
            i = k - 1;
        }
        // W6: remaining separators and terminators become neutral.
        for (int i = start; i < end; i++) {
            final int t = types[i];
            if (t == ES || t == ET || t == CS) types[i] = ON;
        }
        // W7: EN after L context becomes L.
        strong = sos;
        for (int i = start; i < end; i++) {
            final int t = types[i];
            if (t == L || t == R) strong = t;
            else if (t == EN && strong == L) types[i] = L;
        }
        // N1/N2: neutrals take the surrounding direction, else the embedding direction.
        for (int i = start; i < end; i++) {
            if (!neutral(types[i])) continue;
            int k = i;
            while (k < end && neutral(types[k])) k++;
            final int before = i > start ? strongOf(types[i - 1]) : sos;
            final int after = k < end ? strongOf(types[k]) : eos;
            final int resolved = before == after ? before : ((level & 1) == 0 ? L : R);
            for (int j = i; j < k; j++) types[j] = resolved;
            i = k - 1;
        }
        // I1/I2: implicit levels.
        for (int i = start; i < end; i++) {
            final int t = types[i];
            int lv = levels[i];
            if ((lv & 1) == 0) {
                if (t == R) lv += 1;
                else if (t == AN || t == EN) lv += 2;
            } else if (t == L || t == EN || t == AN) {
                lv += 1;
            }
            levels[i] = (byte) lv;
        }
    }

    private static boolean neutral(int t) {
        return t == B || t == S || t == WS || t == ON || t == BN;
    }

    private static int strongOf(int t) {
        return t == EN || t == AN ? R : t;
    }

    private void buildRuns() {
        int count = 0;
        for (int i = 0; i < mLength; i++) if (i == 0 || mLevels[i] != mLevels[i - 1]) count++;
        if (mLength == 0) count = 1;
        mRunStarts = new int[count + 1];
        mRunLevels = new byte[count];
        int r = 0;
        for (int i = 0; i < mLength; i++) {
            if (i == 0 || mLevels[i] != mLevels[i - 1]) {
                mRunStarts[r] = i;
                mRunLevels[r] = mLevels[i];
                r++;
            }
        }
        if (mLength == 0) mRunLevels[0] = (byte) mBaseLevel;
        mRunStarts[count] = mLength;
    }

    public Bidi createLineBidi(int lineStart, int lineLimit) {
        if (lineStart < 0 || lineLimit < 0 || lineStart > lineLimit || lineLimit > mLength) {
            throw new IllegalArgumentException("Invalid ranges (start=" + lineStart + ", limit="
                    + lineLimit + ", length=" + mLength + ")");
        }
        final byte[] levels = new byte[lineLimit - lineStart];
        System.arraycopy(mLevels, lineStart, levels, 0, levels.length);
        return new Bidi(levels.length, mBaseLevel, levels);
    }

    public boolean isMixed() {
        return !isLeftToRight() && !isRightToLeft();
    }

    public boolean isLeftToRight() {
        return mRunLevels.length == 1 && (mRunLevels[0] & 1) == 0 && (mLength > 0 || mBaseLevel == 0);
    }

    public boolean isRightToLeft() {
        return mRunLevels.length == 1 && (mRunLevels[0] & 1) == 1;
    }

    public int getLength() {
        return mLength;
    }

    public boolean baseIsLeftToRight() {
        return mBaseLevel == 0;
    }

    public int getBaseLevel() {
        return mBaseLevel;
    }

    public int getLevelAt(int offset) {
        return offset >= 0 && offset < mLength ? mLevels[offset] : mBaseLevel;
    }

    public int getRunCount() {
        return mRunLevels.length;
    }

    public int getRunLevel(int run) {
        return run >= 0 && run < mRunLevels.length ? mRunLevels[run] : mBaseLevel;
    }

    public int getRunStart(int run) {
        return run >= 0 && run < mRunLevels.length ? mRunStarts[run] : mLength;
    }

    public int getRunLimit(int run) {
        return run >= 0 && run < mRunLevels.length ? mRunStarts[run + 1] : mLength;
    }

    /** True when the text contains right-to-left characters or bidi controls. */
    public static boolean requiresBidi(char[] text, int start, int limit) {
        if (text == null) throw new NullPointerException();
        if (start < 0 || start > limit || limit > text.length) {
            throw new IllegalArgumentException("Value start " + start + " is out of range 0 to " + limit);
        }
        for (int i = start; i < limit; i++) {
            final char c = text[i];
            // Fast path: Latin, Greek and Cyrillic below U+0590 never require reordering.
            if (c < 0x0590) continue;
            int cp = c;
            if (Character.isHighSurrogate(c) && i + 1 < limit && Character.isLowSurrogate(text[i + 1])) {
                cp = Character.toCodePoint(c, text[++i]);
            }
            final int cls = TextProperties.bidi(cp);
            if (cls == R || cls == AL || cls == AN || (cls >= LRE && cls <= PDI)) return true;
        }
        return false;
    }

    public static void reorderVisually(byte[] levels, int levelStart, Object[] objects, int objectStart,
                                       int count) {
        if (count < 0) throw new IllegalArgumentException("count " + count + " must be >= 0");
        if (levelStart < 0 || levelStart + count > levels.length) {
            throw new IllegalArgumentException("levelStart " + levelStart + " and count " + count
                    + " out of range [0, " + levels.length + "]");
        }
        if (objectStart < 0 || objectStart + count > objects.length) {
            throw new IllegalArgumentException("objectStart " + objectStart + " and count " + count
                    + " out of range [0, " + objects.length + "]");
        }
        int highest = 0, lowestOdd = Integer.MAX_VALUE;
        for (int i = 0; i < count; i++) {
            final int lv = levels[levelStart + i];
            highest = Math.max(highest, lv);
            if ((lv & 1) != 0) lowestOdd = Math.min(lowestOdd, lv);
        }
        final Object[] items = new Object[count];
        System.arraycopy(objects, objectStart, items, 0, count);
        final int[] order = new int[count];
        for (int i = 0; i < count; i++) order[i] = i;
        // L2: reverse every maximal run at or above each level, from the highest down.
        for (int level = highest; level >= lowestOdd && level > 0; level--) {
            for (int i = 0; i < count; i++) {
                if (levels[levelStart + order[i]] < level) continue;
                int k = i;
                while (k < count && levels[levelStart + order[k]] >= level) k++;
                for (int a = i, b = k - 1; a < b; a++, b--) {
                    final int tmp = order[a];
                    order[a] = order[b];
                    order[b] = tmp;
                }
                i = k;
            }
        }
        for (int i = 0; i < count; i++) objects[objectStart + i] = items[order[i]];
    }

    @Override
    public String toString() {
        return getClass().getName() + "[direction: " + (isMixed() ? "mixed" : isRightToLeft() ? "rtl" : "ltr")
                + " baseLevel: " + mBaseLevel + " length: " + mLength + " runs: " + getRunCount() + "]";
    }
}
