package java.text;

import java.util.Locale;

/**
 * Multi-level collation over canonically decomposed text.
 *
 * Strings are compared first by base letters with case folded (primary), then by
 * accents (secondary), then by case (tertiary). Spaces sort before punctuation,
 * punctuation before digits and digits before letters, so "a" < "B" < "c" and
 * "e" < "é" < "f". Canonically equivalent strings compare equal. Language-specific
 * tailorings (contractions, alphabet reordering) are not applied.
 */
public class RuleBasedCollator extends Collator {
    private final String rules;

    RuleBasedCollator(Locale locale) {
        this.rules = "";
    }

    public RuleBasedCollator(String rules) throws ParseException {
        if (rules == null) throw new NullPointerException("rules == null");
        this.rules = rules;
    }

    public String getRules() {
        return rules;
    }

    @Override
    public int compare(String source, String target) {
        if (source == null || target == null) throw new NullPointerException();
        if (source.equals(target)) return 0;
        final boolean decompose = getDecomposition() != NO_DECOMPOSITION;
        final String a = decompose ? Normalizer.normalize(source, Normalizer.Form.NFD) : source;
        final String b = decompose ? Normalizer.normalize(target, Normalizer.Form.NFD) : target;
        final int strength = getStrength();
        int result = compareLevel(a, b, 0);
        if (result != 0 || strength == PRIMARY) return result;
        result = compareLevel(a, b, 1);
        if (result != 0 || strength == SECONDARY) return result;
        result = compareLevel(a, b, 2);
        if (result != 0 || strength == TERTIARY) return result;
        return Integer.signum(a.compareTo(b));
    }

    /** Compares one level; characters with weight 0 are ignorable at that level. */
    private static int compareLevel(String a, String b, int level) {
        int i = 0, j = 0;
        final int n = a.length(), m = b.length();
        while (true) {
            int wa = 0, wb = 0;
            while (i < n && (wa = weight(a.codePointAt(i), level)) == 0) i += Character.charCount(a.codePointAt(i));
            while (j < m && (wb = weight(b.codePointAt(j), level)) == 0) j += Character.charCount(b.codePointAt(j));
            if (i >= n || j >= m) {
                if (i >= n && j >= m) return 0;
                return i >= n ? -1 : 1;
            }
            if (wa != wb) return wa < wb ? -1 : 1;
            i += Character.charCount(a.codePointAt(i));
            j += Character.charCount(b.codePointAt(j));
        }
    }

    static boolean isMark(int cp) {
        final int type = Character.getType(cp);
        return type == Character.NON_SPACING_MARK || type == Character.ENCLOSING_MARK
                || type == Character.COMBINING_SPACING_MARK || Normalizer.combiningClass(cp) != 0;
    }

    static int weight(int cp, int level) {
        final int type = Character.getType(cp);
        if (type == Character.FORMAT || type == Character.CONTROL) return 0;
        final boolean mark = isMark(cp);
        final int base = mark ? cp : fold(cp);
        switch (level) {
            case 0:
                // Marks only distinguish strings at the secondary level.
                return mark ? 0 : primaryGroup(base) << 21 | Character.toLowerCase(base);
            case 1:
                if (mark) return 1 + cp;
                return base != cp ? 1 + cp : 0;
            default:
                if (mark) return 0;
                return Character.isUpperCase(base) || Character.isTitleCase(base) ? 2 : 1;
        }
    }

    private static int primaryGroup(int cp) {
        if (Character.isWhitespace(cp)) return 1;
        if (Character.isLetter(cp)) return 4;
        if (Character.isDigit(cp)) return 3;
        return 2;
    }

    /** Base letter for letters whose accent is not a separate combining mark. */
    private static int fold(int cp) {
        if (cp < 0xC0 || cp > 0xFFFF) return cp;
        final int index = FOLD_FROM.indexOf((char) cp);
        return index >= 0 ? FOLD_TO.charAt(index) : cp;
    }

    private static final String FOLD_FROM = "ØøĐđĦħıŁłŦŧƀǤǥ";
    private static final String FOLD_TO = "OoDdHhiLlTtbGg";

    @Override
    public CollationKey getCollationKey(String source) {
        if (source == null) return null;
        return new Key(source, this);
    }

    @Override
    public int hashCode() {
        return rules.hashCode() ^ getStrength();
    }

    @Override
    public boolean equals(Object obj) {
        return super.equals(obj) && rules.equals(((RuleBasedCollator) obj).rules);
    }

    private static final class Key extends CollationKey {
        private final RuleBasedCollator collator;

        Key(String source, RuleBasedCollator collator) {
            super(source);
            this.collator = (RuleBasedCollator) collator.clone();
        }

        @Override
        public int compareTo(CollationKey target) {
            return collator.compare(getSourceString(), target.getSourceString());
        }

        @Override
        public byte[] toByteArray() {
            final String s = Normalizer.normalize(getSourceString(), Normalizer.Form.NFD);
            final java.io.ByteArrayOutputStream out = new java.io.ByteArrayOutputStream();
            for (int level = 0; level <= Math.min(collator.getStrength(), TERTIARY); level++) {
                for (int i = 0; i < s.length(); ) {
                    final int cp = s.codePointAt(i);
                    final int w = weight(cp, level);
                    if (w != 0) {
                        out.write(w >>> 16);
                        out.write(w >>> 8);
                        out.write(w);
                    }
                    i += Character.charCount(cp);
                }
                out.write(0);
            }
            return out.toByteArray();
        }
    }
}
