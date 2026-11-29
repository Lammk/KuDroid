package android.text;

import android.graphics.Paint;
import java.util.ArrayList;

/** Multi-line immutable text layout supporting word wrapping, maxLines, and ellipsis. */
public class StaticLayout extends Layout {
    public static final int BREAK_STRATEGY_SIMPLE = 0;
    public static final int BREAK_STRATEGY_HIGH_QUALITY = 1;
    public static final int BREAK_STRATEGY_BALANCED = 2;

    public static final int HYPHENATION_FREQUENCY_NONE = 0;
    public static final int HYPHENATION_FREQUENCY_NORMAL = 1;
    public static final int HYPHENATION_FREQUENCY_FULL = 2;

    private final int mEllipsizedWidth;
    private final int mTopPad;
    private final int mBottomPad;

    public StaticLayout() {
        this("", new TextPaint(), 0, Alignment.ALIGN_NORMAL, 1f, 0f, true);
    }

    public StaticLayout(CharSequence source, TextPaint paint, int width,
            Alignment align, float spacingmult, float spacingadd, boolean includepad) {
        this(source, 0, source != null ? source.length() : 0, paint, width, align,
                spacingmult, spacingadd, includepad, null, width, Integer.MAX_VALUE);
    }

    public StaticLayout(CharSequence source, int bufstart, int bufend, TextPaint paint,
            int outerwidth, Alignment align, float spacingmult, float spacingadd,
            boolean includepad) {
        this(source, bufstart, bufend, paint, outerwidth, align, spacingmult, spacingadd,
                includepad, null, outerwidth, Integer.MAX_VALUE);
    }

    public StaticLayout(CharSequence source, int bufstart, int bufend, TextPaint paint,
            int outerwidth, Alignment align, float spacingmult, float spacingadd,
            boolean includepad, TextUtils.TruncateAt ellipsize, int ellipsizedWidth) {
        this(source, bufstart, bufend, paint, outerwidth, align, spacingmult, spacingadd,
                includepad, ellipsize, ellipsizedWidth, Integer.MAX_VALUE);
    }

    public StaticLayout(CharSequence source, int bufstart, int bufend, TextPaint paint,
            int outerwidth, Alignment align, TextDirectionHeuristic textDir,
            float spacingmult, float spacingadd, boolean includepad,
            TextUtils.TruncateAt ellipsize, int ellipsizedWidth, int maxLines) {
        this(source, bufstart, bufend, paint, outerwidth, align, spacingmult, spacingadd,
                includepad, ellipsize, ellipsizedWidth, maxLines);
    }

    private StaticLayout(CharSequence source, int bufstart, int bufend, TextPaint paint,
            int outerwidth, Alignment align, float spacingmult, float spacingadd,
            boolean includepad, TextUtils.TruncateAt ellipsize, int ellipsizedWidth, int maxLines) {
        super(sliceSource(source, bufstart, bufend),
                paint != null ? paint : new TextPaint(),
                Math.max(0, outerwidth),
                align != null ? align : Alignment.ALIGN_NORMAL,
                spacingmult, spacingadd);
        mEllipsizedWidth = ellipsizedWidth > 0 ? ellipsizedWidth : Math.max(0, outerwidth);
        Paint.FontMetricsInt fmi = new Paint.FontMetricsInt();
        getPaint().getFontMetricsInt(fmi);
        mTopPad = includepad ? (fmi.top - fmi.ascent) : 0;
        mBottomPad = includepad ? (fmi.bottom - fmi.descent) : 0;
        computeLines(fmi, includepad, ellipsize, Math.max(1, maxLines));
    }

    private static CharSequence sliceSource(CharSequence source, int start, int end) {
        if (source == null) return "";
        int s = Math.max(0, Math.min(start, source.length()));
        int e = Math.max(s, Math.min(end, source.length()));
        return (s == 0 && e == source.length()) ? source : source.subSequence(s, e);
    }

    private void computeLines(Paint.FontMetricsInt fmi, boolean includepad,
            TextUtils.TruncateAt ellipsize, int maxLines) {
        final CharSequence text = getText();
        final TextPaint paint = getPaint();
        final int len = text.length();
        final int width = getWidth();

        ArrayList<Integer> lineStarts = new ArrayList<>();
        ArrayList<Float> lineWidths = new ArrayList<>();
        ArrayList<Integer> ellStarts = new ArrayList<>();
        ArrayList<Integer> ellCounts = new ArrayList<>();

        int pos = 0;
        while (pos <= len && lineStarts.size() < maxLines) {
            lineStarts.add(pos);
            if (pos == len) {
                lineWidths.add(0f);
                ellStarts.add(0);
                ellCounts.add(0);
                break;
            }
            int nl = pos;
            while (nl < len && text.charAt(nl) != '\n') nl++;

            boolean isLastAllowed = (lineStarts.size() == maxLines);
            if (width <= 0) {
                float w = paint.measureText(text, pos, nl);
                lineWidths.add(w);
                ellStarts.add(0);
                ellCounts.add(0);
                pos = nl < len ? nl + 1 : len + 1;
                if (pos == len && nl < len && lineStarts.size() < maxLines) {
                    continue;
                }
                if (nl == len) break;
                continue;
            }

            float paraWidth = paint.measureText(text, pos, nl);
            if (paraWidth <= width) {
                if (isLastAllowed && nl < len && ellipsize == TextUtils.TruncateAt.END) {
                    float ellW = paint.measureText("\u2026");
                    int fit = paint.breakText(text, pos, nl, true, Math.max(0f, mEllipsizedWidth - ellW), null);
                    lineWidths.add(Math.min(width, paint.measureText(text, pos, pos + fit) + ellW));
                    ellStarts.add(fit);
                    ellCounts.add(len - (pos + fit));
                    pos = len;
                    break;
                }
                lineWidths.add(paraWidth);
                ellStarts.add(0);
                ellCounts.add(0);
                if (nl == len) {
                    pos = len;
                    break;
                }
                pos = nl + 1;
                if (pos == len && lineStarts.size() < maxLines) {
                    lineStarts.add(len);
                    lineWidths.add(0f);
                    ellStarts.add(0);
                    ellCounts.add(0);
                    break;
                }
                continue;
            }

            if (isLastAllowed) {
                if (ellipsize != null) {
                    float ellW = paint.measureText("\u2026");
                    int fit = paint.breakText(text, pos, nl, true, Math.max(0f, mEllipsizedWidth - ellW), null);
                    lineWidths.add(Math.min(width, paint.measureText(text, pos, pos + fit) + ellW));
                    ellStarts.add(fit);
                    ellCounts.add(len - (pos + fit));
                } else {
                    float[] mw = new float[1];
                    int fit = Math.max(1, paint.breakText(text, pos, nl, true, width, mw));
                    lineWidths.add(mw[0]);
                    ellStarts.add(0);
                    ellCounts.add(0);
                }
                pos = len;
                break;
            }

            float[] mw = new float[1];
            int fit = paint.breakText(text, pos, nl, true, width, mw);
            if (fit <= 0) fit = 1;
            int breakAt = pos + fit;
            if (breakAt < nl) {
                int space = breakAt;
                while (space > pos && text.charAt(space - 1) != ' ' && text.charAt(space - 1) != '\t') {
                    space--;
                }
                if (space > pos) {
                    breakAt = space;
                    int trimEnd = breakAt;
                    while (trimEnd > pos && (text.charAt(trimEnd - 1) == ' ' || text.charAt(trimEnd - 1) == '\t')) {
                        trimEnd--;
                    }
                    mw[0] = paint.measureText(text, pos, trimEnd);
                }
            }
            lineWidths.add(mw[0]);
            ellStarts.add(0);
            ellCounts.add(0);
            pos = breakAt;
            while (pos < nl && text.charAt(pos) == ' ') pos++;
            if (pos == nl && nl < len) {
                pos = nl + 1;
                if (pos == len && lineStarts.size() < maxLines) {
                    lineStarts.add(len);
                    lineWidths.add(0f);
                    ellStarts.add(0);
                    ellCounts.add(0);
                    break;
                }
            }
        }

        if (lineStarts.isEmpty()) {
            lineStarts.add(0);
            lineWidths.add(0f);
            ellStarts.add(0);
            ellCounts.add(0);
        }

        int lineCount = lineStarts.size();
        int[] starts = new int[lineCount + 1];
        int[] tops = new int[lineCount + 1];
        int[] baselines = new int[lineCount];
        float[] widths = new float[lineCount];
        int[] eStarts = new int[lineCount];
        int[] eCounts = new int[lineCount];

        int ascent = fmi.ascent;
        int descent = fmi.descent;
        int rawHeight = Math.max(1, descent - ascent);
        int spacedHeight = Math.max(1, Math.round(rawHeight * getSpacingMultiplier() + getSpacingAdd()));

        int y = 0;
        for (int i = 0; i < lineCount; i++) {
            starts[i] = lineStarts.get(i);
            tops[i] = y;
            int topExtra = (i == 0 && includepad) ? (fmi.top - fmi.ascent) : 0;
            baselines[i] = y - (ascent + topExtra);
            int lineH = (i == lineCount - 1) ? rawHeight : spacedHeight;
            if (i == 0 && includepad) lineH -= topExtra;
            if (i == lineCount - 1 && includepad) lineH += (fmi.bottom - fmi.descent);
            y += Math.max(1, lineH);
            widths[i] = lineWidths.get(i);
            eStarts[i] = ellStarts.get(i);
            eCounts[i] = ellCounts.get(i);
        }
        starts[lineCount] = len;
        tops[lineCount] = y;
        setLineData(starts, tops, baselines, widths, eStarts, eCounts);
    }

    @Override
    public int getEllipsizedWidth() { return mEllipsizedWidth; }

    @Override
    public int getTopPadding() { return mTopPad; }

    @Override
    public int getBottomPadding() { return mBottomPad; }

    public static final class Builder {
        private CharSequence mText;
        private int mStart;
        private int mEnd;
        private TextPaint mPaint;
        private int mWidth;
        private Alignment mAlignment = Alignment.ALIGN_NORMAL;
        private float mSpacingMult = 1.0f;
        private float mSpacingAdd = 0.0f;
        private boolean mIncludePad = true;
        private int mEllipsizedWidth;
        private TextUtils.TruncateAt mEllipsize;
        private int mMaxLines = Integer.MAX_VALUE;

        private Builder() {}

        public static Builder obtain(CharSequence source, int start, int end,
                TextPaint paint, int width) {
            Builder b = new Builder();
            b.mText = source;
            b.mStart = start;
            b.mEnd = end;
            b.mPaint = paint;
            b.mWidth = width;
            b.mEllipsizedWidth = width;
            return b;
        }

        public Builder setText(CharSequence source) {
            mText = source;
            mStart = 0;
            mEnd = source != null ? source.length() : 0;
            return this;
        }

        public Builder setAlignment(Alignment alignment) {
            mAlignment = alignment != null ? alignment : Alignment.ALIGN_NORMAL;
            return this;
        }

        public Builder setTextDirection(TextDirectionHeuristic textDir) { return this; }

        public Builder setLineSpacing(float spacingAdd, float spacingMult) {
            mSpacingAdd = spacingAdd;
            mSpacingMult = spacingMult;
            return this;
        }

        public Builder setIncludePad(boolean includePad) {
            mIncludePad = includePad;
            return this;
        }

        public Builder setUseLineSpacingFromFallbacks(boolean value) { return this; }

        public Builder setEllipsizedWidth(int ellipsizedWidth) {
            mEllipsizedWidth = ellipsizedWidth;
            return this;
        }

        public Builder setEllipsize(TextUtils.TruncateAt ellipsize) {
            mEllipsize = ellipsize;
            return this;
        }

        public Builder setMaxLines(int maxLines) {
            mMaxLines = maxLines;
            return this;
        }

        public Builder setBreakStrategy(int breakStrategy) { return this; }
        public Builder setHyphenationFrequency(int hyphenationFrequency) { return this; }
        public Builder setIndents(int[] leftIndents, int[] rightIndents) { return this; }
        public Builder setJustificationMode(int justificationMode) { return this; }
        public Builder setAddLastLineLineSpacing(boolean value) { return this; }

        public StaticLayout build() {
            return new StaticLayout(mText, mStart, mEnd, mPaint, mWidth, mAlignment,
                    mSpacingMult, mSpacingAdd, mIncludePad, mEllipsize, mEllipsizedWidth, mMaxLines);
        }
    }
}
