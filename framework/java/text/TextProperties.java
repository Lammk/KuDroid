package java.text;

/** Unicode property lookups over the generated range tables. */
final class TextProperties {
    private TextProperties() {}

    // Grapheme_Cluster_Break codes.
    static final int GB_OTHER = 0, GB_CR = 1, GB_LF = 2, GB_CONTROL = 3, GB_EXTEND = 4, GB_ZWJ = 5,
            GB_RI = 6, GB_PREPEND = 7, GB_SPACING_MARK = 8, GB_L = 9, GB_V = 10, GB_T = 11,
            GB_LV = 12, GB_LVT = 13;

    // Word_Break codes.
    static final int WB_OTHER = 0, WB_CR = 1, WB_LF = 2, WB_NEWLINE = 3, WB_EXTEND = 4, WB_ZWJ = 5,
            WB_RI = 6, WB_FORMAT = 7, WB_KATAKANA = 8, WB_HEBREW = 9, WB_ALETTER = 10,
            WB_SINGLE_QUOTE = 11, WB_DOUBLE_QUOTE = 12, WB_MIDNUMLET = 13, WB_MIDLETTER = 14,
            WB_MIDNUM = 15, WB_NUMERIC = 16, WB_EXTENDNUMLET = 17, WB_WSEGSPACE = 18;

    // Line_Break codes.
    static final int LB_XX = 0, LB_BK = 1, LB_CR = 2, LB_LF = 3, LB_NL = 4, LB_SP = 5, LB_ZW = 6,
            LB_WJ = 7, LB_GL = 8, LB_CM = 9, LB_ZWJ = 10, LB_BA = 11, LB_BB = 12, LB_HY = 13,
            LB_B2 = 14, LB_CL = 15, LB_CP = 16, LB_EX = 17, LB_IN = 18, LB_NS = 19, LB_OP = 20,
            LB_QU = 21, LB_IS = 22, LB_NU = 23, LB_PO = 24, LB_PR = 25, LB_SY = 26, LB_AL = 27,
            LB_HL = 28, LB_ID = 29, LB_EB = 30, LB_EM = 31, LB_H2 = 32, LB_H3 = 33, LB_JL = 34,
            LB_JV = 35, LB_JT = 36, LB_RI = 37, LB_AI = 38, LB_SA = 39, LB_CJ = 40, LB_SG = 41,
            LB_CB = 42;

    private static int lookup(String data, int cp) {
        int low = 0, high = data.length() / 3 - 1;
        while (low < high) {
            final int mid = (low + high + 1) >>> 1;
            final int start = (data.charAt(mid * 3) << 16) | data.charAt(mid * 3 + 1);
            if (start <= cp) low = mid;
            else high = mid - 1;
        }
        return data.charAt(low * 3 + 2);
    }

    static int grapheme(int cp) {
        return lookup(TextTableGrapheme.DATA, cp);
    }

    static int word(int cp) {
        return lookup(TextTableWord.DATA, cp);
    }

    static int line(int cp) {
        return lookup(TextTableLine.DATA, cp);
    }

    /** Bidi class using java.lang.Character DIRECTIONALITY_* numbering. */
    static int bidi(int cp) {
        return Character.getDirectionality(cp);
    }

    static boolean pictographic(int cp) {
        return lookup(TextTablePictographic.DATA, cp) != 0;
    }
}
