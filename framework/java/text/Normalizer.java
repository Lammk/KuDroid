package java.text;

/**
 * Unicode normalization (UAX #15) over the generated decomposition, combining-class and
 * composition-exclusion tables, with algorithmic Hangul syllables.
 */
public final class Normalizer {

    public enum Form {
        NFD,
        NFC,
        NFKD,
        NFKC
    }

    private Normalizer() {
    }

    // Hangul syllable algorithm constants.
    private static final int S_BASE = 0xAC00, L_BASE = 0x1100, V_BASE = 0x1161, T_BASE = 0x11A7;
    private static final int L_COUNT = 19, V_COUNT = 21, T_COUNT = 28;
    private static final int N_COUNT = V_COUNT * T_COUNT, S_COUNT = L_COUNT * N_COUNT;

    // Decomposition index: code points sorted, with offsets into DECOMPOSITIONS.
    private static int[] sCodePoints;
    private static int[] sOffsets;
    // Composition pairs: (first << 21 | second) sorted, with the composite.
    private static long[] sPairs;
    private static int[] sComposites;

    private static synchronized void ensureTables() {
        if (sCodePoints != null) return;
        final String data = NormalizerData.DECOMPOSITIONS;
        int count = 0;
        for (int i = 0; i < data.length(); i += 3 + (data.charAt(i + 2) & 0x7FFF)) count++;
        final int[] codePoints = new int[count];
        final int[] offsets = new int[count];
        final java.util.ArrayList<long[]> pairs = new java.util.ArrayList<long[]>();
        int n = 0;
        for (int i = 0; i < data.length(); ) {
            final int cp = (data.charAt(i) << 16) | data.charAt(i + 1);
            final int header = data.charAt(i + 2);
            final int length = header & 0x7FFF;
            codePoints[n] = cp;
            offsets[n] = i;
            n++;
            if ((header & 0x8000) != 0 && !excluded(cp)) {
                // Primary composites decompose canonically to exactly two code points.
                final String mapping = data.substring(i + 3, i + 3 + length);
                final int first = mapping.codePointAt(0);
                final int firstLen = Character.charCount(first);
                if (firstLen < mapping.length()) {
                    final int second = mapping.codePointAt(firstLen);
                    if (firstLen + Character.charCount(second) == mapping.length()) {
                        pairs.add(new long[] {((long) first << 21) | second, cp});
                    }
                }
            }
            i += 3 + length;
        }
        final long[] keys = new long[pairs.size()];
        final int[] values = new int[pairs.size()];
        final Integer[] order = new Integer[pairs.size()];
        for (int i = 0; i < order.length; i++) order[i] = i;
        java.util.Arrays.sort(order, new java.util.Comparator<Integer>() {
            @Override
            public int compare(Integer a, Integer b) {
                return Long.compare(pairs.get(a)[0], pairs.get(b)[0]);
            }
        });
        for (int i = 0; i < order.length; i++) {
            keys[i] = pairs.get(order[i])[0];
            values[i] = (int) pairs.get(order[i])[1];
        }
        sPairs = keys;
        sComposites = values;
        sOffsets = offsets;
        sCodePoints = codePoints;
    }

    private static boolean excluded(int cp) {
        final int[] list = NormalizerData.COMPOSITION_EXCLUSIONS;
        int low = 0, high = list.length;
        while (low < high) {
            final int mid = (low + high) >>> 1;
            if (list[mid] <= cp) low = mid + 1;
            else high = mid;
        }
        return (low & 1) == 1;
    }

    static int combiningClass(int cp) {
        final String data = NormalizerData.COMBINING_CLASSES;
        int low = 0, high = data.length() / 3 - 1;
        while (low < high) {
            final int mid = (low + high + 1) >>> 1;
            final int start = (data.charAt(mid * 3) << 16) | data.charAt(mid * 3 + 1);
            if (start <= cp) low = mid;
            else high = mid - 1;
        }
        return data.charAt(low * 3 + 2);
    }

    /** Appends the full decomposition of |cp|; compatibility mappings only when |compat|. */
    private static void decompose(int cp, boolean compat, StringBuilder out) {
        if (cp >= S_BASE && cp < S_BASE + S_COUNT) {
            final int s = cp - S_BASE;
            out.append((char) (L_BASE + s / N_COUNT));
            out.append((char) (V_BASE + (s % N_COUNT) / T_COUNT));
            final int t = s % T_COUNT;
            if (t != 0) out.append((char) (T_BASE + t));
            return;
        }
        final int index = java.util.Arrays.binarySearch(sCodePoints, cp);
        if (index >= 0) {
            final String data = NormalizerData.DECOMPOSITIONS;
            final int offset = sOffsets[index];
            final int header = data.charAt(offset + 2);
            if ((header & 0x8000) != 0 || compat) {
                final String mapping = data.substring(offset + 3, offset + 3 + (header & 0x7FFF));
                for (int i = 0; i < mapping.length(); ) {
                    final int c = mapping.codePointAt(i);
                    decompose(c, compat, out);
                    i += Character.charCount(c);
                }
                return;
            }
        }
        out.appendCodePoint(cp);
    }

    /** Canonical ordering: stable sort of each run of non-starters by combining class. */
    private static int[] reorder(String text) {
        final int[] cps = toCodePoints(text);
        for (int i = 1; i < cps.length; i++) {
            final int cc = combiningClass(cps[i]);
            if (cc == 0) continue;
            int j = i;
            while (j > 0) {
                final int prev = combiningClass(cps[j - 1]);
                if (prev <= cc) break;
                final int tmp = cps[j - 1];
                cps[j - 1] = cps[j];
                cps[j] = tmp;
                j--;
            }
        }
        return cps;
    }

    private static int composePair(int first, int second) {
        if (first >= L_BASE && first < L_BASE + L_COUNT && second >= V_BASE && second < V_BASE + V_COUNT) {
            return S_BASE + ((first - L_BASE) * V_COUNT + (second - V_BASE)) * T_COUNT;
        }
        if (first >= S_BASE && first < S_BASE + S_COUNT && (first - S_BASE) % T_COUNT == 0
                && second > T_BASE && second < T_BASE + T_COUNT) {
            return first + (second - T_BASE);
        }
        final int index = java.util.Arrays.binarySearch(sPairs, ((long) first << 21) | second);
        return index >= 0 ? sComposites[index] : -1;
    }

    private static String compose(int[] cps) {
        if (cps.length == 0) return "";
        int starter = -1;
        int lastClass = -1;
        int out = 0;
        for (int i = 0; i < cps.length; i++) {
            final int cp = cps[i];
            final int cc = combiningClass(cp);
            if (starter >= 0 && (lastClass < cc || (lastClass == 0 && out - 1 == starter))) {
                final int composite = composePair(cps[starter], cp);
                if (composite >= 0 && (lastClass < cc || out - 1 == starter)) {
                    cps[starter] = composite;
                    continue;
                }
            }
            if (cc == 0) {
                starter = out;
                lastClass = 0;
            } else {
                lastClass = cc;
            }
            cps[out++] = cp;
        }
        return fromCodePoints(cps, out);
    }

    public static String normalize(CharSequence src, Form form) {
        if (src == null) throw new NullPointerException("src == null");
        if (form == null) throw new NullPointerException("form == null");
        final String text = src.toString();
        if (isAscii(text)) return text;
        ensureTables();
        final boolean compat = form == Form.NFKD || form == Form.NFKC;
        final StringBuilder decomposed = new StringBuilder(text.length() + 8);
        for (int i = 0; i < text.length(); ) {
            final int cp = text.codePointAt(i);
            decompose(cp, compat, decomposed);
            i += Character.charCount(cp);
        }
        final int[] ordered = reorder(decomposed.toString());
        if (form == Form.NFD || form == Form.NFKD) return fromCodePoints(ordered, ordered.length);
        return compose(ordered);
    }

    public static boolean isNormalized(CharSequence src, Form form) {
        if (src == null) throw new NullPointerException("src == null");
        if (form == null) throw new NullPointerException("form == null");
        final String text = src.toString();
        return isAscii(text) || normalize(text, form).equals(text);
    }

    private static int[] toCodePoints(String text) {
        int count = 0;
        for (int i = 0; i < text.length(); count++) i += Character.charCount(text.codePointAt(i));
        final int[] out = new int[count];
        for (int i = 0, n = 0; i < text.length(); n++) {
            out[n] = text.codePointAt(i);
            i += Character.charCount(out[n]);
        }
        return out;
    }

    private static String fromCodePoints(int[] cps, int count) {
        final StringBuilder sb = new StringBuilder(count);
        for (int i = 0; i < count; i++) sb.appendCodePoint(cps[i]);
        return sb.toString();
    }

    private static boolean isAscii(String text) {
        for (int i = 0; i < text.length(); i++) {
            if (text.charAt(i) >= 0x80) return false;
        }
        return true;
    }
}
