package android.text.style;

import android.graphics.Paint;
import android.text.TextPaint;

public interface LineHeightSpan extends ParagraphStyle, WrapTogetherSpan {
    void chooseHeight(CharSequence text, int start, int end,
            int spanstartv, int lineHeight, Paint.FontMetricsInt fm);

    interface WithDensity extends LineHeightSpan {
        void chooseHeight(CharSequence text, int start, int end,
                int spanstartv, int lineHeight, Paint.FontMetricsInt fm, TextPaint paint);
    }

    class Standard implements LineHeightSpan {
        private final int mHeight;

        public Standard(int height) {
            if (height <= 0) {
                throw new IllegalArgumentException("Height: " + height + " must be positive");
            }
            mHeight = height;
        }

        public int getHeight() {
            return mHeight;
        }

        @Override
        public void chooseHeight(CharSequence text, int start, int end,
                int spanstartv, int lineHeight, Paint.FontMetricsInt fm) {
            if (fm == null) return;
            final int originHeight = fm.descent - fm.ascent;
            if (originHeight <= 0) return;
            final float ratio = (float) mHeight / (float) originHeight;
            fm.descent = Math.round(fm.descent * ratio);
            fm.ascent = fm.descent - mHeight;
        }
    }
}
