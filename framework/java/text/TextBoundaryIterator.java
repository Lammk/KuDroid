package java.text;

import static java.text.TextProperties.*;

/**
 * Rule-based boundaries: extended grapheme clusters and words follow UAX #29, lines follow
 * the UAX #14 default rules, sentences use the UAX #29 terminator rules in reduced form.
 * No dictionary is used, so scripts written without spaces break per character.
 */
final class TextBoundaryIterator extends BreakIterator {
    static final int CHARACTER = 0;
    static final int WORD = 1;
    static final int LINE = 2;
    static final int SENTENCE = 3;

    private final int mKind;
    private CharacterIterator mText;
    private int[] mBounds = new int[] {0};
    private int mCount = 1;
    private int mIndex;

    // Scratch for one analysis pass; offsets are relative to the text start.
    private int[] mCps;
    private int[] mOffsets;
    private int[] mClasses;
    private boolean[] mAttached;

    TextBoundaryIterator(int kind) {
        mKind = kind;
        mText = new StringCharacterIterator("");
    }

    @Override
    public Object clone() {
        TextBoundaryIterator copy = (TextBoundaryIterator) super.clone();
        copy.mText = (CharacterIterator) mText.clone();
        return copy;
    }

    @Override
    public int first() {
        mIndex = 0;
        return mBounds[0];
    }

    @Override
    public int last() {
        mIndex = mCount - 1;
        return mBounds[mIndex];
    }

    @Override
    public int next(int n) {
        int result = current();
        while (n > 0 && result != DONE) {
            result = next();
            n--;
        }
        while (n < 0 && result != DONE) {
            result = previous();
            n++;
        }
        return result;
    }

    @Override
    public int next() {
        if (mIndex >= mCount - 1) {
            mIndex = mCount - 1;
            return DONE;
        }
        return mBounds[++mIndex];
    }

    @Override
    public int previous() {
        if (mIndex <= 0) return DONE;
        return mBounds[--mIndex];
    }

    private void checkOffset(int offset) {
        if (offset < mBounds[0] || offset > mBounds[mCount - 1]) {
            throw new IllegalArgumentException("offset out of bounds");
        }
    }

    /** Index of the first boundary greater than |offset|, or mCount. */
    private int indexAfter(int offset) {
        int low = 0, high = mCount;
        while (low < high) {
            final int mid = (low + high) >>> 1;
            if (mBounds[mid] <= offset) low = mid + 1;
            else high = mid;
        }
        return low;
    }

    @Override
    public int following(int offset) {
        checkOffset(offset);
        final int i = indexAfter(offset);
        if (i >= mCount) {
            mIndex = mCount - 1;
            return DONE;
        }
        mIndex = i;
        return mBounds[i];
    }

    @Override
    public int preceding(int offset) {
        checkOffset(offset);
        int i = indexAfter(offset) - 1;
        if (i >= 0 && mBounds[i] == offset) i--;
        if (i < 0) {
            mIndex = 0;
            return DONE;
        }
        mIndex = i;
        return mBounds[i];
    }

    @Override
    public boolean isBoundary(int offset) {
        checkOffset(offset);
        final int i = indexAfter(offset) - 1;
        if (i >= 0 && mBounds[i] == offset) {
            mIndex = i;
            return true;
        }
        following(offset);
        return false;
    }

    @Override
    public int current() {
        return mBounds[mIndex];
    }

    @Override
    public CharacterIterator getText() {
        return mText;
    }

    @Override
    public void setText(CharacterIterator newText) {
        if (newText == null) throw new NullPointerException();
        mText = newText;
        final int begin = newText.getBeginIndex();
        final int end = Math.max(begin, newText.getEndIndex());
        final char[] chars = new char[end - begin];
        final int saved = newText.getIndex();
        int n = 0;
        for (char c = newText.first(); c != CharacterIterator.DONE && n < chars.length; c = newText.next()) {
            chars[n++] = c;
        }
        // A DONE-valued character in the text ends iteration early; read the rest by index.
        for (; n < chars.length; n++) chars[n] = newText.setIndex(begin + n);
        newText.setIndex(saved);
        analyze(chars, begin);
        mIndex = 0;
    }

    private void analyze(char[] chars, int base) {
        final int length = chars.length;
        if (mCps == null || mCps.length < length + 1) {
            final int size = Math.max(16, length + 1);
            mCps = new int[size];
            mOffsets = new int[size];
            mClasses = new int[size];
            mAttached = new boolean[size];
        }
        int n = 0;
        for (int i = 0; i < length; ) {
            final char c = chars[i];
            int cp = c;
            int width = 1;
            if (Character.isHighSurrogate(c) && i + 1 < length && Character.isLowSurrogate(chars[i + 1])) {
                cp = Character.toCodePoint(c, chars[i + 1]);
                width = 2;
            }
            mCps[n] = cp;
            mOffsets[n] = i;
            n++;
            i += width;
        }
        mOffsets[n] = length;
        final int[] bounds = new int[n + 1];
        int count = 0;
        bounds[count++] = base;
        switch (mKind) {
            case CHARACTER:
                for (int i = 0; i < n; i++) mClasses[i] = grapheme(mCps[i]);
                for (int i = 1; i < n; i++) if (graphemeBreak(i, n)) bounds[count++] = base + mOffsets[i];
                break;
            case WORD:
                classifyWords(n);
                for (int i = 1; i < n; i++) if (wordBreak(i, n)) bounds[count++] = base + mOffsets[i];
                break;
            case LINE:
                classifyLines(n);
                for (int i = 1; i < n; i++) if (lineBreak(i)) bounds[count++] = base + mOffsets[i];
                break;
            default:
                for (int i = 1; i < n; i++) if (sentenceBreak(i, n)) bounds[count++] = base + mOffsets[i];
                break;
        }
        if (n > 0) bounds[count++] = base + length;
        mBounds = bounds;
        mCount = count;
    }

    // ---- extended grapheme clusters (UAX #29 GB rules)

    private boolean graphemeBreak(int i, int n) {
        final int a = mClasses[i - 1], b = mClasses[i];
        if (a == GB_CR && b == GB_LF) return false;                                   // GB3
        if (a == GB_CR || a == GB_LF || a == GB_CONTROL) return true;                 // GB4
        if (b == GB_CR || b == GB_LF || b == GB_CONTROL) return true;                 // GB5
        if (a == GB_L && (b == GB_L || b == GB_V || b == GB_LV || b == GB_LVT)) return false;  // GB6
        if ((a == GB_LV || a == GB_V) && (b == GB_V || b == GB_T)) return false;      // GB7
        if ((a == GB_LVT || a == GB_T) && b == GB_T) return false;                    // GB8
        if (b == GB_EXTEND || b == GB_ZWJ) return false;                              // GB9
        if (b == GB_SPACING_MARK) return false;                                       // GB9a
        if (a == GB_PREPEND) return false;                                            // GB9b
        if (a == GB_ZWJ && pictographic(mCps[i])) {                                   // GB11
            int k = i - 2;
            while (k >= 0 && mClasses[k] == GB_EXTEND) k--;
            if (k >= 0 && pictographic(mCps[k])) return false;
        }
        if (a == GB_RI && b == GB_RI) return oddRun(i - 1, GB_RI);                    // GB12, GB13
        return true;                                                                  // GB999
    }

    /** True when the run of |cls| ending at |end| has even length, so a pair is complete. */
    private boolean oddRun(int end, int cls) {
        int run = 0;
        for (int k = end; k >= 0 && mClasses[k] == cls; k--) run++;
        return run % 2 == 0;
    }

    // ---- words (UAX #29 WB rules)

    private void classifyWords(int n) {
        for (int i = 0; i < n; i++) {
            final int c = word(mCps[i]);
            mClasses[i] = c;
            // WB4: extenders attach to the preceding character except after a line break.
            final boolean extender = c == WB_EXTEND || c == WB_FORMAT || c == WB_ZWJ;
            mAttached[i] = extender && i > 0 && (mAttached[i - 1] || !newline(mClasses[i - 1]));
        }
    }

    private static boolean newline(int c) {
        return c == WB_CR || c == WB_LF || c == WB_NEWLINE;
    }

    private static boolean letter(int c) {
        return c == WB_ALETTER || c == WB_HEBREW;
    }

    private static boolean midNumLetQ(int c) {
        return c == WB_MIDNUMLET || c == WB_SINGLE_QUOTE;
    }

    /** Class of the unattached character before |i| (with its extenders), or -1. */
    private int wordBefore(int i) {
        int k = i - 1;
        while (k >= 0 && mAttached[k]) k--;
        return k;
    }

    /** Index of the unattached character after |i|, or -1. */
    private int wordAfter(int i, int n) {
        int k = i + 1;
        while (k < n && mAttached[k]) k++;
        return k < n ? k : -1;
    }

    private boolean wordBreak(int i, int n) {
        final int a = mClasses[i - 1], b = mClasses[i];
        if (a == WB_CR && b == WB_LF) return false;                                   // WB3
        if (newline(a) || newline(b)) return true;                                    // WB3a, WB3b
        if (a == WB_ZWJ && pictographic(mCps[i])) return false;                       // WB3c
        if (a == WB_WSEGSPACE && b == WB_WSEGSPACE) return false;                     // WB3d
        if (mAttached[i]) return false;                                               // WB4
        final int ia = wordBefore(i);
        final int A = mClasses[ia];
        final int ia2 = ia > 0 ? wordBefore(ia) : -1;
        final int A2 = ia2 >= 0 ? mClasses[ia2] : -1;
        final int ib2 = wordAfter(i, n);
        final int B2 = ib2 >= 0 ? mClasses[ib2] : -1;
        if (letter(A) && letter(b)) return false;                                     // WB5
        if (letter(A) && (b == WB_MIDLETTER || midNumLetQ(b)) && letter(B2)) return false;  // WB6
        if (letter(A2) && (A == WB_MIDLETTER || midNumLetQ(A)) && letter(b)) return false;  // WB7
        if (A == WB_HEBREW && b == WB_SINGLE_QUOTE) return false;                     // WB7a
        if (A == WB_HEBREW && b == WB_DOUBLE_QUOTE && B2 == WB_HEBREW) return false;  // WB7b
        if (A2 == WB_HEBREW && A == WB_DOUBLE_QUOTE && b == WB_HEBREW) return false;  // WB7c
        if (A == WB_NUMERIC && b == WB_NUMERIC) return false;                         // WB8
        if (letter(A) && b == WB_NUMERIC) return false;                               // WB9
        if (A == WB_NUMERIC && letter(b)) return false;                               // WB10
        if (A2 == WB_NUMERIC && (A == WB_MIDNUM || midNumLetQ(A)) && b == WB_NUMERIC) return false;  // WB11
        if (A == WB_NUMERIC && (b == WB_MIDNUM || midNumLetQ(b)) && B2 == WB_NUMERIC) return false;  // WB12
        if (A == WB_KATAKANA && b == WB_KATAKANA) return false;                       // WB13
        if ((letter(A) || A == WB_NUMERIC || A == WB_KATAKANA || A == WB_EXTENDNUMLET)
                && b == WB_EXTENDNUMLET) return false;                                // WB13a
        if (A == WB_EXTENDNUMLET && (letter(b) || b == WB_NUMERIC || b == WB_KATAKANA)) return false;  // WB13b
        if (A == WB_RI && b == WB_RI) {                                               // WB15, WB16
            int run = 0;
            for (int k = ia; k >= 0; k = wordBefore(k)) {
                if (mClasses[k] != WB_RI) break;
                run++;
                if (k == 0) break;
            }
            return run % 2 == 0;
        }
        return true;                                                                  // WB999
    }

    // ---- lines (UAX #14 default rules)

    private void classifyLines(int n) {
        for (int i = 0; i < n; i++) {
            int c = line(mCps[i]);
            // LB1: resolve classes without a default line breaking behaviour.
            if (c == LB_AI || c == LB_SG || c == LB_XX || c == LB_SA) c = LB_AL;
            else if (c == LB_CJ) c = LB_NS;
            mClasses[i] = c;
        }
        // LB9: combining marks and ZWJ take the class of the character they follow.
        for (int i = 0; i < n; i++) {
            final int c = mClasses[i];
            mAttached[i] = false;
            if (c != LB_CM && c != LB_ZWJ) continue;
            if (i > 0) {
                final int base = mClasses[i - 1];
                if (base != LB_BK && base != LB_CR && base != LB_LF && base != LB_NL && base != LB_SP
                        && base != LB_ZW) {
                    mAttached[i] = true;
                    continue;
                }
            }
        }
    }

    /** Effective class after LB9 and LB10. */
    private int lineClass(int k) {
        while (k > 0 && mAttached[k]) k--;
        final int c = mClasses[k];
        return c == LB_CM || c == LB_ZWJ ? LB_AL : c;
    }

    /** Index of the last character before |i| that is not a space (with attached marks). */
    private int beforeSpaces(int i) {
        int k = i - 1;
        while (k >= 0 && (mAttached[k] || mClasses[k] == LB_SP)) {
            if (!mAttached[k] && mClasses[k] != LB_SP) break;
            k--;
        }
        while (k > 0 && mAttached[k]) k--;
        return k;
    }

    private static boolean eastAsian(int cp) {
        return (cp >= 0x2E80 && cp <= 0x303F) || (cp >= 0x3040 && cp <= 0x9FFF)
                || (cp >= 0xF900 && cp <= 0xFAFF) || (cp >= 0xFE30 && cp <= 0xFE4F)
                || (cp >= 0xFF00 && cp <= 0xFF60) || (cp >= 0xFFE0 && cp <= 0xFFE6)
                || (cp >= 0x20000 && cp <= 0x3FFFD);
    }

    private boolean lineBreak(int i) {
        final int a = mClasses[i - 1], b = mClasses[i];
        if (a == LB_BK) return true;                                                  // LB4
        if (a == LB_CR && b == LB_LF) return false;                                   // LB5
        if (a == LB_CR || a == LB_LF || a == LB_NL) return true;                      // LB5
        if (b == LB_BK || b == LB_CR || b == LB_LF || b == LB_NL) return false;       // LB6
        if (b == LB_SP || b == LB_ZW) return false;                                   // LB7
        final int ks = beforeSpaces(i);
        final int K = ks >= 0 ? lineClass(ks) : -1;
        if (K == LB_ZW) return true;                                                  // LB8
        if (a == LB_ZWJ) return false;                                                // LB8a
        if (mAttached[i]) return false;                                               // LB9
        final int A = lineClass(i - 1);
        final int B = lineClass(i);
        if (A == LB_WJ || B == LB_WJ) return false;                                   // LB11
        if (A == LB_GL) return false;                                                 // LB12
        if (B == LB_GL && A != LB_SP && A != LB_BA && A != LB_HY) return false;       // LB12a
        if (B == LB_CL || B == LB_CP || B == LB_EX || B == LB_IS || B == LB_SY) return false;  // LB13
        if (K == LB_OP) return false;                                                 // LB14
        if (K == LB_QU && B == LB_OP) return false;                                   // LB15
        if ((K == LB_CL || K == LB_CP) && B == LB_NS) return false;                   // LB16
        if (K == LB_B2 && B == LB_B2) return false;                                   // LB17
        if (A == LB_SP) return true;                                                  // LB18
        if (A == LB_QU || B == LB_QU) return false;                                   // LB19
        if (A == LB_CB || B == LB_CB) return true;                                    // LB20
        if (B == LB_BA || B == LB_HY || B == LB_NS || A == LB_BB) return false;       // LB21
        if (A == LB_HY || A == LB_BA) {                                               // LB21a
            int k = i - 1;
            while (k > 0 && mAttached[k]) k--;
            if (k > 0 && lineClass(k - 1) == LB_HL) return false;
        }
        if (A == LB_SY && B == LB_HL) return false;                                   // LB21b
        if (B == LB_IN) return false;                                                 // LB22
        final boolean alA = A == LB_AL || A == LB_HL, alB = B == LB_AL || B == LB_HL;
        if ((alA && B == LB_NU) || (A == LB_NU && alB)) return false;                 // LB23
        if (A == LB_PR && (B == LB_ID || B == LB_EB || B == LB_EM)) return false;     // LB23a
        if ((A == LB_ID || A == LB_EB || A == LB_EM) && B == LB_PO) return false;
        if ((A == LB_PR || A == LB_PO) && alB) return false;                          // LB24
        if (alA && (B == LB_PR || B == LB_PO)) return false;
        if (((A == LB_CL || A == LB_CP || A == LB_NU) && (B == LB_PO || B == LB_PR))  // LB25
                || ((A == LB_PO || A == LB_PR) && (B == LB_OP || B == LB_NU))
                || ((A == LB_HY || A == LB_IS || A == LB_NU || A == LB_SY) && B == LB_NU)) {
            return false;
        }
        if (A == LB_JL && (B == LB_JL || B == LB_JV || B == LB_H2 || B == LB_H3)) return false;  // LB26
        if ((A == LB_JV || A == LB_H2) && (B == LB_JV || B == LB_JT)) return false;
        if ((A == LB_JT || A == LB_H3) && B == LB_JT) return false;
        final boolean hangulA = A == LB_JL || A == LB_JV || A == LB_JT || A == LB_H2 || A == LB_H3;
        final boolean hangulB = B == LB_JL || B == LB_JV || B == LB_JT || B == LB_H2 || B == LB_H3;
        if ((hangulA && B == LB_PO) || (A == LB_PR && hangulB)) return false;         // LB27
        if (alA && alB) return false;                                                 // LB28
        if (A == LB_IS && alB) return false;                                          // LB29
        if ((alA || A == LB_NU) && B == LB_OP && !eastAsian(mCps[i])) return false;   // LB30
        if (A == LB_CP && (alB || B == LB_NU)) {
            int k = i - 1;
            while (k > 0 && mAttached[k]) k--;
            if (!eastAsian(mCps[k])) return false;
        }
        if (A == LB_RI && B == LB_RI) {                                               // LB30a
            int run = 0;
            for (int k = i - 1; k >= 0; k--) {
                if (mAttached[k]) continue;
                if (mClasses[k] != LB_RI) break;
                run++;
            }
            return run % 2 == 0;
        }
        if (A == LB_EB && B == LB_EM) return false;                                   // LB30b
        return true;                                                                  // LB31
    }

    // ---- sentences: terminators followed by closing punctuation and spaces

    private static boolean sentenceTerminal(int cp) {
        return cp == '!' || cp == '?' || cp == 0x3002 || cp == 0xFF01 || cp == 0xFF1F || cp == 0xFF61
                || cp == 0x203C || cp == 0x203D || cp == 0x2047 || cp == 0x2048 || cp == 0x2049;
    }

    private static boolean closing(int cp) {
        return cp == ')' || cp == ']' || cp == '}' || cp == '"' || cp == '\'' || cp == 0x00BB
                || cp == 0x2019 || cp == 0x201D || cp == 0x203A || cp == 0x300D || cp == 0x300F;
    }

    private static boolean separator(int cp) {
        return cp == '\n' || cp == '\r' || cp == 0x85 || cp == 0x2028 || cp == 0x2029;
    }

    private boolean sentenceBreak(int i, int n) {
        final int prev = mCps[i - 1], cur = mCps[i];
        if (prev == '\r' && cur == '\n') return false;
        if (separator(prev)) return true;
        if (Character.isWhitespace(cur) || closing(cur) || cur == '.' || sentenceTerminal(cur)) return false;
        // Walk back over spaces and closing punctuation to the terminator.
        int k = i - 1;
        while (k >= 0 && (Character.isWhitespace(mCps[k]) && !separator(mCps[k]))) k--;
        while (k >= 0 && closing(mCps[k])) k--;
        if (k < 0) return false;
        final int term = mCps[k];
        if (sentenceTerminal(term)) return true;
        if (term != '.') return false;
        // A full stop ends a sentence before an upper-case start, not inside "3.14" or "e.g. x".
        final boolean spaced = k < i - 1;
        if (!spaced) return false;
        return !Character.isLowerCase(cur) && !Character.isDigit(cur);
    }
}
