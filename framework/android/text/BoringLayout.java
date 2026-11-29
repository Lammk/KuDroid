package android.text;

import android.graphics.Paint;

/** Single-line layout for text containing no newlines or bidirectional runs. */
public class BoringLayout extends Layout {
    public static class Metrics extends Paint.FontMetricsInt {
        public int width;

        @Override
        public String toString() {
            return super.toString() + " width=" + width;
        }
    }

    private final int mEllipsizedWidth;
    private final int mTopPad;
    private final int mBottomPad;

    public BoringLayout(CharSequence source, TextPaint paint, int outerwidth,
            Alignment align, float spacingMult, float spacingAdd,
            Metrics metrics, boolean includePad) {
        this(source, paint, outerwidth, align, spacingMult, spacingAdd,
                metrics, includePad, null, outerwidth);
    }

    public BoringLayout(CharSequence source, TextPaint paint, int outerwidth,
            Alignment align, float spacingMult, float spacingAdd,
            Metrics metrics, boolean includePad,
            TextUtils.TruncateAt ellipsize, int ellipsizedWidth) {
        super(source != null ? source : "",
                paint != null ? paint : new TextPaint(),
                Math.max(0, outerwidth),
                align != null ? align : Alignment.ALIGN_NORMAL,
                spacingMult, spacingAdd);
        mEllipsizedWidth = ellipsizedWidth > 0 ? ellipsizedWidth : Math.max(0, outerwidth);
        Paint.FontMetricsInt fmi = metrics != null ? metrics : getPaint().getFontMetricsInt();
        mTopPad = includePad ? (fmi.top - fmi.ascent) : 0;
        mBottomPad = includePad ? (fmi.bottom - fmi.descent) : 0;

        CharSequence text = getText();
        int len = text.length();
        float lineW = metrics != null && metrics.width > 0
                ? metrics.width : getPaint().measureText(text, 0, len);
        int[] eStarts = { 0 };
        int[] eCounts = { 0 };
        if (ellipsize != null && mEllipsizedWidth > 0 && lineW > mEllipsizedWidth) {
            float ellW = getPaint().measureText("\u2026");
            int fit = getPaint().breakText(text, 0, len, true, Math.max(0f, mEllipsizedWidth - ellW), null);
            lineW = Math.min(mEllipsizedWidth, getPaint().measureText(text, 0, fit) + ellW);
            eStarts[0] = fit;
            eCounts[0] = len - fit;
        }
        int ascent = includePad ? fmi.top : fmi.ascent;
        int descent = includePad ? fmi.bottom : fmi.descent;
        int height = Math.max(1, descent - ascent);
        setLineData(new int[] { 0, len },
                new int[] { 0, height },
                new int[] { -ascent },
                new float[] { lineW },
                eStarts, eCounts);
    }

    public static BoringLayout make(CharSequence source, TextPaint paint, int outerWidth,
            Alignment align, float spacingMult, float spacingAdd,
            Metrics metrics, boolean includePad) {
        return new BoringLayout(source, paint, outerWidth, align, spacingMult, spacingAdd,
                metrics, includePad);
    }

    public static BoringLayout make(CharSequence source, TextPaint paint, int outerWidth,
            Alignment align, float spacingMult, float spacingAdd,
            Metrics metrics, boolean includePad,
            TextUtils.TruncateAt ellipsize, int ellipsizedWidth) {
        return new BoringLayout(source, paint, outerWidth, align, spacingMult, spacingAdd,
                metrics, includePad, ellipsize, ellipsizedWidth);
    }

    public BoringLayout replaceOrMake(CharSequence source, TextPaint paint, int outerwidth,
            Alignment align, float spacingMult, float spacingAdd,
            Metrics metrics, boolean includePad) {
        return make(source, paint, outerwidth, align, spacingMult, spacingAdd, metrics, includePad);
    }

    public BoringLayout replaceOrMake(CharSequence source, TextPaint paint, int outerwidth,
            Alignment align, float spacingMult, float spacingAdd,
            Metrics metrics, boolean includePad,
            TextUtils.TruncateAt ellipsize, int ellipsizedWidth) {
        return make(source, paint, outerwidth, align, spacingMult, spacingAdd,
                metrics, includePad, ellipsize, ellipsizedWidth);
    }

    public static Metrics isBoring(CharSequence text, TextPaint paint) {
        return isBoring(text, paint, null);
    }

    public static Metrics isBoring(CharSequence text, TextPaint paint, Metrics metrics) {
        return isBoring(text, paint, null, false, metrics);
    }

    public static Metrics isBoring(CharSequence text, TextPaint paint,
            TextDirectionHeuristic textDir, boolean useFallbackLineSpacing, Metrics metrics) {
        if (text == null || paint == null) return null;
        int len = text.length();
        for (int i = 0; i < len; i++) {
            char c = text.charAt(i);
            if (c == '\n' || c == '\t' || (c >= 0x0590 && c <= 0x08FF)) return null;
        }
        Metrics out = metrics != null ? metrics : new Metrics();
        paint.getFontMetricsInt(out);
        out.width = (int) Math.ceil(paint.measureText(text, 0, len));
        return out;
    }

    @Override
    public int getEllipsizedWidth() { return mEllipsizedWidth; }

    @Override
    public int getTopPadding() { return mTopPad; }

    @Override
    public int getBottomPadding() { return mBottomPad; }
}
