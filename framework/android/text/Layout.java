package android.text;

public class Layout {
    private CharSequence mText;
    private TextPaint mPaint;
    private int mWidth;
    private Alignment mAlignment;
    private float mSpacingMult, mSpacingAdd;
    private int[] mStarts = {0, 0};
    private int[] mTops = {0, 0};
    private int[] mBaselines = {0};
    private float[] mWidths = {0};
    private int[] mEllipsisStarts, mEllipsisCounts;
    public Layout() { this("", new TextPaint(), 0, Alignment.ALIGN_NORMAL, 1f, 0f); }
    public Layout(CharSequence text, TextPaint paint, int width, Alignment align, float spacingMult, float spacingAdd) {
        if (width < 0) throw new IllegalArgumentException("negative layout width");
        mText = text;
        mPaint = paint;
        mWidth = width;
        mAlignment = align;
        mSpacingMult = spacingMult;
        mSpacingAdd = spacingAdd;
    }

    // Use the same line data as the measuring and drawing implementation.
    protected final void setLineData(int[] starts, int[] tops, int[] baselines, float[] widths,
            int[] ellipsisStarts, int[] ellipsisCounts) {
        mStarts = starts;
        mTops = tops;
        mBaselines = baselines;
        mWidths = widths;
        mEllipsisStarts = ellipsisStarts;
        mEllipsisCounts = ellipsisCounts;
    }
    public final CharSequence getText() { return mText; }
    public final TextPaint getPaint() { return mPaint; }
    public final int getWidth() { return mWidth; }
    public final Alignment getAlignment() { return mAlignment; }
    public final float getSpacingMultiplier() { return mSpacingMult; }
    public final float getSpacingAdd() { return mSpacingAdd; }
    public int getLineCount() { return mBaselines.length; }
    public int getHeight() { return getLineTop(getLineCount()); }
    public int getLineStart(int line) { return mStarts[line]; }
    public int getLineEnd(int line) { return getLineStart(line + 1); }
    public int getLineTop(int line) { return mTops[line]; }
    public int getLineBottom(int line) { return getLineTop(line + 1); }
    public int getLineBaseline(int line) { return mBaselines[line]; }
    public int getLineAscent(int line) { return getLineTop(line) - getLineBaseline(line); }
    public int getLineDescent(int line) { return getLineBottom(line) - getLineBaseline(line); }
    public float getLineWidth(int line) { return mWidths[line]; }
    public float getLineMax(int line) { return getLineWidth(line); }
    public int getEllipsizedWidth() { return mWidth; }
    public int getEllipsisStart(int line) { return mEllipsisStarts == null ? 0 : mEllipsisStarts[line]; }
    public int getEllipsisCount(int line) { return mEllipsisCounts == null ? 0 : mEllipsisCounts[line]; }
    public int getLineForVertical(int vertical) {
        int low = 0, high = getLineCount() - 1;
        while (low < high) {
            int middle = (low + high + 1) / 2;
            if (getLineTop(middle) <= vertical) low = middle; else high = middle - 1;
        }
        return low;
    }
    public int getLineForOffset(int offset) {
        int low = 0, high = getLineCount() - 1;
        while (low < high) {
            int middle = (low + high + 1) / 2;
            if (getLineStart(middle) <= offset) low = middle; else high = middle - 1;
        }
        return low;
    }

    public static float getDesiredWidth(CharSequence source, TextPaint paint) {
        return getDesiredWidth(source, 0, source != null ? source.length() : 0, paint);
    }

    public static float getDesiredWidth(CharSequence source, int start, int end, TextPaint paint) {
        if (source == null || paint == null || start >= end) return 0f;
        float max = 0f;
        int lineStart = start;
        for (int i = start; i <= end; i++) {
            if (i == end || source.charAt(i) == '\n') {
                float w = paint.measureText(source, lineStart, i);
                if (w > max) max = w;
                lineStart = i + 1;
            }
        }
        return max;
    }

    public void draw(android.graphics.Canvas canvas) {
        if (canvas == null || mText == null || mPaint == null) return;
        int lines = getLineCount();
        for (int i = 0; i < lines; i++) {
            int s = getLineStart(i);
            int e = getLineEnd(i);
            while (e > s && (mText.charAt(e - 1) == '\n' || mText.charAt(e - 1) == '\r')) e--;
            if (e <= s) continue;
            String lineText;
            int ellCount = getEllipsisCount(i);
            if (ellCount > 0) {
                int ellStart = Math.min(e - s, Math.max(0, getEllipsisStart(i)));
                lineText = mText.subSequence(s, s + ellStart).toString() + "\u2026";
            } else {
                lineText = mText.subSequence(s, e).toString();
            }
            float x = 0f;
            float lineW = getLineWidth(i);
            if (mAlignment == Alignment.ALIGN_CENTER) {
                x = (mWidth - lineW) * 0.5f;
            } else if (mAlignment == Alignment.ALIGN_OPPOSITE || mAlignment == Alignment.ALIGN_RIGHT) {
                x = mWidth - lineW;
            }
            canvas.drawText(lineText, x, getLineBaseline(i), mPaint);
        }
    }

    public int getParagraphDirection(int line) { return 1; }
    public boolean getLineContainsTab(int line) { return false; }
    public float getPrimaryHorizontal(int offset) {
        int line = getLineForOffset(offset);
        int start = getLineStart(line);
        int clamped = Math.max(start, Math.min(offset, getLineEnd(line)));
        return mPaint != null && mText != null ? mPaint.measureText(mText, start, clamped) : 0f;
    }
    public float getSecondaryHorizontal(int offset) { return getPrimaryHorizontal(offset); }
    public float getLineLeft(int line) {
        if (mAlignment == Alignment.ALIGN_CENTER) return (mWidth - getLineWidth(line)) * 0.5f;
        if (mAlignment == Alignment.ALIGN_OPPOSITE || mAlignment == Alignment.ALIGN_RIGHT) {
            return mWidth - getLineWidth(line);
        }
        return 0f;
    }
    public float getLineRight(int line) { return getLineLeft(line) + getLineWidth(line); }

    /** Lines are laid out left to right, so no character is right to left here. */
    public boolean isRtlCharAt(int offset) { return false; }

    public Alignment getParagraphAlignment(int line) { return mAlignment; }

    /** Character offset on |line| nearest to |horiz|, measured from the line's left edge. */
    public int getOffsetForHorizontal(int line, float horiz) {
        final int start = getLineStart(line);
        int end = getLineEnd(line);
        if (mText == null || mPaint == null) return start;
        // The line break itself is not a caret position on that line.
        if (line < getLineCount() - 1) {
            while (end > start && (mText.charAt(end - 1) == '\n' || mText.charAt(end - 1) == '\r')) end--;
        }
        final float x = horiz - getLineLeft(line);
        if (x <= 0f) return start;
        int best = start;
        float bestDistance = Math.abs(x);
        for (int i = start + 1; i <= end; i++) {
            // Do not split a surrogate pair.
            if (i < end && Character.isLowSurrogate(mText.charAt(i))
                    && Character.isHighSurrogate(mText.charAt(i - 1))) continue;
            final float distance = Math.abs(mPaint.measureText(mText, start, i) - x);
            if (distance < bestDistance) {
                bestDistance = distance;
                best = i;
            } else if (distance > bestDistance) {
                break;
            }
        }
        return best;
    }

    public int getOffsetForHorizontal(int line, float horiz, boolean primary) {
        return getOffsetForHorizontal(line, horiz);
    }
    public int getTopPadding() { return 0; }
    public int getBottomPadding() { return 0; }

    public enum Alignment {
        ALIGN_NORMAL, ALIGN_OPPOSITE, ALIGN_CENTER, ALIGN_LEFT, ALIGN_RIGHT
    }
}
