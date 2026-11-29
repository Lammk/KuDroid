package android.graphics;

/** Stores style and color information for drawing. */





public class Paint {
    /** drawing style: fill. */
    public static final int STYLE_FILL = 0;
    /** drawing type: stroke. */
    public static final int STYLE_STROKE = 1;
    /** drawing style: fill and stroke. */
    public static final int STYLE_FILL_AND_STROKE = 2;

    /** alignment: left. */
    public static final int ALIGN_LEFT = 0;
    /** alignment: center. */
    public static final int ALIGN_CENTER = 1;
    /** alignment: right. */
    public static final int ALIGN_RIGHT = 2;

    public static final int ANTI_ALIAS_FLAG = 0x01;
    public static final int FILTER_BITMAP_FLAG = 0x02;
    public static final int DITHER_FLAG = 0x04;
    public static final int UNDERLINE_TEXT_FLAG = 0x08;
    public static final int STRIKE_THRU_TEXT_FLAG = 0x10;
    public static final int FAKE_BOLD_TEXT_FLAG = 0x20;
    public static final int LINEAR_TEXT_FLAG = 0x40;
    public static final int SUBPIXEL_TEXT_FLAG = 0x80;
    public static final int EMBEDDED_BITMAP_TEXT_FLAG = 0x400;
    public static final int HINTING_OFF = 0x0;
    public static final int HINTING_ON = 0x1;

    private int mFlags = 0;
    private int mColor = 0xFF000000;
    private long mColorLong = Color.pack(0xFF000000);
    private int mStyle = STYLE_FILL;
    private float mStrokeWidth = 0.0f;
    private float mStrokeMiter = 4.0f;
    private float mTextSize = 12.0f;
    private float mTextScaleX = 1.0f;
    private float mTextSkewX = 0.0f;
    private float mLetterSpacing = 0.0f;
    private int mTextAlign = ALIGN_LEFT;
    private int mHinting = HINTING_ON;
    private boolean mAntiAlias = false;
    private boolean mElegantTextHeight = false;
    private String mFontFeatureSettings = null;
    private String mFontVariationSettings = null;
    private android.os.LocaleList mLocales = null;
    private Typeface mTypeface = null;
    private ColorFilter mColorFilter = null;
    private MaskFilter mMaskFilter = null;
    private PathEffect mPathEffect = null;
    private BlendMode mBlendMode = null;
    private float mShadowRadius, mShadowDx, mShadowDy;
    private int mShadowColor;
    private float mCachedMetricsSize = -1f;
    private int mCachedMetricsStyle = -1;
    private final float[] mCachedMetrics = new float[5];

    private static native float nativeMeasureText(String text, float textSize, int style);
    private static native void nativeGetFontMetrics(float textSize, int style, float[] outMetrics);

    private int typefaceStyle() {
        return mTypeface != null ? mTypeface.getStyle() : 0;
    }

    private float[] loadMetrics() {
        final int style = typefaceStyle();
        if (mCachedMetricsSize == mTextSize && mCachedMetricsStyle == style) {
            return mCachedMetrics;
        }
        try {
            nativeGetFontMetrics(mTextSize, style, mCachedMetrics);
            if (mCachedMetrics[2] > mCachedMetrics[1]) {
                mCachedMetricsSize = mTextSize;
                mCachedMetricsStyle = style;
                return mCachedMetrics;
            }
        } catch (Throwable ignored) {}
        float s = mTextSize > 0f ? mTextSize : 12f;
        mCachedMetrics[0] = -s * 1.06f;
        mCachedMetrics[1] = -s * 0.92f;
        mCachedMetrics[2] = s * 0.24f;
        mCachedMetrics[3] = s * 0.30f;
        mCachedMetrics[4] = 0f;
        mCachedMetricsSize = mTextSize;
        mCachedMetricsStyle = style;
        return mCachedMetrics;
    }

    public Paint() {
    }

    public Paint(int flags) {
        setFlags(flags);
    }

    public Paint(Paint paint) {
        if (paint != null) set(paint);
    }

    public void reset() {
        mFlags = 0;
        mColor = 0xFF000000;
        mColorLong = Color.pack(0xFF000000);
        mStyle = STYLE_FILL;
        mEnumStyle = Style.FILL;
        mTextAlign = ALIGN_LEFT;
        mEnumAlign = Align.LEFT;
        mStrokeWidth = 0.0f;
        mStrokeMiter = 4.0f;
        mCap = Cap.BUTT;
        mJoin = Join.MITER;
        mTextSize = 12.0f;
        mTextScaleX = 1.0f;
        mTextSkewX = 0.0f;
        mLetterSpacing = 0.0f;
        mHinting = HINTING_ON;
        mAntiAlias = false;
        mElegantTextHeight = false;
        mFontFeatureSettings = null;
        mFontVariationSettings = null;
        mLocales = null;
        mTypeface = null;
        mColorFilter = null;
        mMaskFilter = null;
        mPathEffect = null;
        mShader = null;
        mXfermode = null;
        mBlendMode = null;
        mShadowRadius = 0f;
        mShadowDx = 0f;
        mShadowDy = 0f;
        mShadowColor = 0;
    }

    /** Copy every drawing attribute of |src| into this paint. */
    public void set(Paint src) {
        if (src == this || src == null) return;
        mFlags = src.mFlags;
        mColor = src.mColor;
        mColorLong = src.mColorLong;
        mStyle = src.mStyle;
        mEnumStyle = src.mEnumStyle;
        mEnumAlign = src.mEnumAlign;
        mStrokeWidth = src.mStrokeWidth;
        mStrokeMiter = src.mStrokeMiter;
        mCap = src.mCap;
        mJoin = src.mJoin;
        mTextSize = src.mTextSize;
        mTextScaleX = src.mTextScaleX;
        mTextSkewX = src.mTextSkewX;
        mLetterSpacing = src.mLetterSpacing;
        mTextAlign = src.mTextAlign;
        mHinting = src.mHinting;
        mAntiAlias = src.mAntiAlias;
        mElegantTextHeight = src.mElegantTextHeight;
        mFontFeatureSettings = src.mFontFeatureSettings;
        mFontVariationSettings = src.mFontVariationSettings;
        mLocales = src.mLocales;
        mTypeface = src.mTypeface;
        mColorFilter = src.mColorFilter;
        mMaskFilter = src.mMaskFilter;
        mPathEffect = src.mPathEffect;
        mShader = src.mShader;
        mXfermode = src.mXfermode;
        mBlendMode = src.mBlendMode;
        mShadowRadius = src.mShadowRadius;
        mShadowDx = src.mShadowDx;
        mShadowDy = src.mShadowDy;
        mShadowColor = src.mShadowColor;
    }

    public int getFlags() {
        return mFlags;
    }

    public void setFlags(int flags) {
        mFlags = flags;
        mAntiAlias = (flags & ANTI_ALIAS_FLAG) != 0;
    }

    public int getHinting() {
        return mHinting;
    }

    public void setHinting(int mode) {
        mHinting = mode;
    }

    public void setColor(int color) {
        mColor = color;
        mColorLong = Color.pack(color);
    }

    public void setColor(long color) {
        mColorLong = color;
        mColor = Color.toArgb(color);
    }

    public int getColor() {
        return mColor;
    }

    public long getColorLong() {
        return mColorLong;
    }

    public void setARGB(int a, int r, int g, int b) {
        setColor(((a & 255) << 24) | ((r & 255) << 16) | ((g & 255) << 8) | (b & 255));
    }

    public void setShadowLayer(float radius, float dx, float dy, int color) {
        mShadowRadius = Math.max(0, radius);
        mShadowDx = dx;
        mShadowDy = dy;
        mShadowColor = color;
    }

    public void setShadowLayer(float radius, float dx, float dy, long shadowColor) {
        setShadowLayer(radius, dx, dy, Color.toArgb(shadowColor));
    }

    public void clearShadowLayer() { mShadowRadius = 0; }
    public float getShadowRadius() { return mShadowRadius; }
    public float getShadowDx() { return mShadowDx; }
    public float getShadowDy() { return mShadowDy; }
    public int getShadowColor() { return mShadowColor; }
    public long getShadowColorLong() { return Color.pack(mShadowColor); }

    public void setStyle(int style) {
        mStyle = style;
        mEnumStyle = style == STYLE_STROKE ? Style.STROKE
                : style == STYLE_FILL_AND_STROKE ? Style.FILL_AND_STROKE : Style.FILL;
    }

    public Style getStyle() {
        return mEnumStyle;
    }

    public int getStyleInt() {
        return mStyle;
    }

    public void setStrokeWidth(float width) {
        mStrokeWidth = width;
    }

    public float getStrokeWidth() {
        return mStrokeWidth;
    }

    public void setStrokeMiter(float miter) {
        if (miter >= 0.0f) mStrokeMiter = miter;
    }

    public float getStrokeMiter() {
        return mStrokeMiter;
    }

    public void setTextSize(float textSize) {
        mTextSize = textSize;
    }

    public float getTextSize() {
        return mTextSize;
    }

    public float getTextScaleX() {
        return mTextScaleX;
    }

    public void setTextScaleX(float scaleX) {
        mTextScaleX = scaleX;
    }

    public float getTextSkewX() {
        return mTextSkewX;
    }

    public void setTextSkewX(float skewX) {
        mTextSkewX = skewX;
    }

    public float getLetterSpacing() {
        return mLetterSpacing;
    }

    public void setLetterSpacing(float letterSpacing) {
        mLetterSpacing = letterSpacing;
    }

    public String getFontFeatureSettings() {
        return mFontFeatureSettings;
    }

    public void setFontFeatureSettings(String settings) {
        mFontFeatureSettings = settings;
    }

    public String getFontVariationSettings() {
        return mFontVariationSettings;
    }

    public boolean setFontVariationSettings(String fontVariationSettings) {
        mFontVariationSettings = fontVariationSettings;
        return true;
    }

    public boolean isElegantTextHeight() {
        return mElegantTextHeight;
    }

    public void setElegantTextHeight(boolean elegant) {
        mElegantTextHeight = elegant;
    }

    public java.util.Locale getTextLocale() {
        if (mLocales != null && !mLocales.isEmpty()) return mLocales.get(0);
        return java.util.Locale.getDefault();
    }

    public void setTextLocale(java.util.Locale locale) {
        if (locale == null) throw new IllegalArgumentException("locale cannot be null");
        mLocales = new android.os.LocaleList(locale);
    }

    public android.os.LocaleList getTextLocales() {
        return mLocales != null ? mLocales : android.os.LocaleList.getDefault();
    }

    public void setTextLocales(android.os.LocaleList locales) {
        if (locales == null || locales.isEmpty()) throw new IllegalArgumentException("locales cannot be null or empty");
        mLocales = locales;
    }

    public boolean hasGlyph(String string) {
        return string != null && !string.isEmpty();
    }

    public void setTextAlign(int align) {
        mTextAlign = align;
        mEnumAlign = align == 1 ? Align.CENTER : align == 2 ? Align.RIGHT : Align.LEFT;
    }

    public Align getTextAlign() {
        return mEnumAlign;
    }

    public int getTextAlignInt() {
        return mTextAlign;
    }

    public void setAntiAlias(boolean aa) {
        mAntiAlias = aa;
        if (aa) mFlags |= ANTI_ALIAS_FLAG;
        else mFlags &= ~ANTI_ALIAS_FLAG;
    }

    public boolean isAntiAlias() {
        return mAntiAlias;
    }

    public void setFilterBitmap(boolean filter) {
        if (filter) mFlags |= FILTER_BITMAP_FLAG;
        else mFlags &= ~FILTER_BITMAP_FLAG;
    }

    public boolean isFilterBitmap() {
        return (mFlags & FILTER_BITMAP_FLAG) != 0;
    }

    public void setDither(boolean dither) {
        if (dither) mFlags |= DITHER_FLAG;
        else mFlags &= ~DITHER_FLAG;
    }

    public boolean isDither() {
        return (mFlags & DITHER_FLAG) != 0;
    }

    public void setUnderlineText(boolean underlineText) {
        if (underlineText) mFlags |= UNDERLINE_TEXT_FLAG;
        else mFlags &= ~UNDERLINE_TEXT_FLAG;
    }

    public boolean isUnderlineText() {
        return (mFlags & UNDERLINE_TEXT_FLAG) != 0;
    }

    public void setStrikeThruText(boolean strikeThruText) {
        if (strikeThruText) mFlags |= STRIKE_THRU_TEXT_FLAG;
        else mFlags &= ~STRIKE_THRU_TEXT_FLAG;
    }

    public boolean isStrikeThruText() {
        return (mFlags & STRIKE_THRU_TEXT_FLAG) != 0;
    }

    public void setFakeBoldText(boolean fakeBoldText) {
        if (fakeBoldText) mFlags |= FAKE_BOLD_TEXT_FLAG;
        else mFlags &= ~FAKE_BOLD_TEXT_FLAG;
    }

    public boolean isFakeBoldText() {
        return (mFlags & FAKE_BOLD_TEXT_FLAG) != 0;
    }

    public void setSubpixelText(boolean subpixelText) {
        if (subpixelText) mFlags |= SUBPIXEL_TEXT_FLAG;
        else mFlags &= ~SUBPIXEL_TEXT_FLAG;
    }

    public boolean isSubpixelText() {
        return (mFlags & SUBPIXEL_TEXT_FLAG) != 0;
    }

    public void setLinearText(boolean linearText) {
        if (linearText) mFlags |= LINEAR_TEXT_FLAG;
        else mFlags &= ~LINEAR_TEXT_FLAG;
    }

    public boolean isLinearText() {
        return (mFlags & LINEAR_TEXT_FLAG) != 0;
    }

    public Typeface setTypeface(Typeface typeface) {
        mTypeface = typeface;
        return typeface;
    }

    public Typeface getTypeface() {
        return mTypeface;
    }

    public ColorFilter setColorFilter(ColorFilter colorFilter) {
        mColorFilter = colorFilter;
        return colorFilter;
    }

    public MaskFilter setMaskFilter(MaskFilter maskfilter) {
        mMaskFilter = maskfilter;
        return maskfilter;
    }

    public MaskFilter getMaskFilter() {
        return mMaskFilter;
    }

    public PathEffect setPathEffect(PathEffect effect) {
        mPathEffect = effect;
        return effect;
    }

    public PathEffect getPathEffect() {
        return mPathEffect;
    }

    public int getAlpha() {
        return mColor >>> 24;
    }

    public void setAlpha(int a) {
        int clamped = a & 255;
        mColor = (clamped << 24) | (mColor & 0x00FFFFFF);
        if ((mColorLong & 0x3FL) == 0L) {
            mColorLong = Color.pack(mColor);
        } else {
            long alpha10 = Math.round((clamped / 255.0f) * 1023.0f) & 0x3FFL;
            mColorLong = (mColorLong & ~(0x3FFL << 6)) | (alpha10 << 6);
        }
    }

    public ColorFilter getColorFilter() {
        return mColorFilter;
    }

    public float measureText(String text) {
        if (text == null) throw new IllegalArgumentException("text is null");
        if (text.isEmpty()) return 0.0f;
        try {
            return nativeMeasureText(text, mTextSize, typefaceStyle());
        } catch (Throwable ignored) {
            return text.length() * mTextSize * 0.54f;
        }
    }

    public float measureText(String text, int start, int end) {
        if (text == null) throw new IllegalArgumentException("text is null");
        if (start < 0 || end < start || end > text.length()) throw new IndexOutOfBoundsException();
        if (start == end) return 0.0f;
        return measureText(text.substring(start, end));
    }

    public float measureText(CharSequence text, int start, int end) {
        if (text == null) throw new IllegalArgumentException("text is null");
        if (start < 0 || end < start || end > text.length()) throw new IndexOutOfBoundsException();
        if (start == end) return 0.0f;
        if (text instanceof String) return measureText((String) text, start, end);
        return measureText(text.subSequence(start, end).toString());
    }

    public float measureText(char[] text, int index, int count) {
        if (text == null) throw new IllegalArgumentException("text is null");
        if (index < 0 || count < 0 || index + count > text.length) throw new ArrayIndexOutOfBoundsException();
        if (count == 0) return 0.0f;
        return measureText(new String(text, index, count));
    }

    public int breakText(CharSequence text, int start, int end, boolean measureForwards,
            float maxWidth, float[] measuredWidth) {
        if (text == null) throw new IllegalArgumentException("text is null");
        if (start < 0 || end < start || end > text.length()) throw new IndexOutOfBoundsException();
        int len = end - start;
        if (len == 0 || maxWidth <= 0f) {
            if (measuredWidth != null && measuredWidth.length > 0) measuredWidth[0] = 0f;
            return 0;
        }
        String slice = text instanceof String ? ((String) text).substring(start, end)
                : text.subSequence(start, end).toString();
        float full = measureText(slice);
        if (full <= maxWidth) {
            if (measuredWidth != null && measuredWidth.length > 0) measuredWidth[0] = full;
            return len;
        }
        int lo = 0, hi = len;
        float bestW = 0f;
        while (lo < hi) {
            int mid = (lo + hi + 1) >>> 1;
            String sub = measureForwards ? slice.substring(0, mid) : slice.substring(len - mid);
            float w = measureText(sub);
            if (w <= maxWidth) {
                lo = mid;
                bestW = w;
            } else {
                hi = mid - 1;
            }
        }
        if (measuredWidth != null && measuredWidth.length > 0) measuredWidth[0] = bestW;
        return lo;
    }

    public int breakText(String text, boolean measureForwards, float maxWidth, float[] measuredWidth) {
        if (text == null) throw new IllegalArgumentException("text is null");
        return breakText(text, 0, text.length(), measureForwards, maxWidth, measuredWidth);
    }

    public int breakText(char[] text, int index, int count, float maxWidth, float[] measuredWidth) {
        if (text == null) throw new IllegalArgumentException("text is null");
        boolean forwards = count >= 0;
        int absCount = Math.abs(count);
        if (index < 0 || index + absCount > text.length) throw new ArrayIndexOutOfBoundsException();
        return breakText(new String(text, index, absCount), 0, absCount, forwards, maxWidth, measuredWidth);
    }

    public float ascent() {
        return loadMetrics()[1];
    }

    public float descent() {
        return loadMetrics()[2];
    }

    public float getFontMetrics(FontMetrics metrics) {
        float[] m = loadMetrics();
        if (metrics != null) {
            metrics.top = m[0];
            metrics.ascent = m[1];
            metrics.descent = m[2];
            metrics.bottom = m[3];
            metrics.leading = m[4];
        }
        return m[2] - m[1] + m[4];
    }

    public FontMetrics getFontMetrics() {
        FontMetrics fm = new FontMetrics();
        getFontMetrics(fm);
        return fm;
    }

    public float getFontSpacing() {
        return getFontMetrics(null);
    }

    public int getFontMetricsInt(FontMetricsInt fmi) {
        float[] m = loadMetrics();
        int ascent = Math.round(m[1]);
        int descent = Math.round(m[2]);
        int leading = Math.round(m[4]);
        if (fmi != null) {
            fmi.top = Math.min(ascent, (int) Math.floor(m[0]));
            fmi.ascent = ascent;
            fmi.descent = descent;
            fmi.bottom = Math.max(descent, (int) Math.ceil(m[3]));
            fmi.leading = leading;
        }
        return descent - ascent + leading;
    }

    public FontMetricsInt getFontMetricsInt() {
        FontMetricsInt fmi = new FontMetricsInt();
        getFontMetricsInt(fmi);
        return fmi;
    }

    /** Stroke end style. Enum-like instances so identity comparisons work. */
    public static final class Cap {
        public static final Cap BUTT = new Cap("BUTT", 0);
        public static final Cap ROUND = new Cap("ROUND", 1);
        public static final Cap SQUARE = new Cap("SQUARE", 2);

        private final String mName;
        private final int mValue;

        private Cap(String name, int value) {
            mName = name;
            mValue = value;
        }

        public int nativeInt() { return mValue; }
        public String name() { return mName; }
        public int ordinal() { return mValue; }
        public static Cap[] values() { return new Cap[] { BUTT, ROUND, SQUARE }; }

        @Override
        public String toString() { return mName; }
    }

    /**
     * Integer font metrics.
     *
     * Was an empty stub, so `fmi.ascent` threw NoSuchFieldError. The fields are
     * public and written directly by Paint and read directly by layout code, which
     * is why they must exist under their exact AOSP names.
     */
    public static class FontMetricsInt {
        /** Distance above the baseline for the tallest glyph; negative. */
        public int top;
        /** Recommended distance above the baseline; negative. */
        public int ascent;
        /** Recommended distance below the baseline; positive. */
        public int descent;
        /** Distance below the baseline for the lowest glyph; positive. */
        public int bottom;
        /** Extra space between lines. */
        public int leading;

        public FontMetricsInt() {}

        @Override
        public String toString() {
            return "FontMetricsInt: top=" + top + " ascent=" + ascent +
                   " descent=" + descent + " bottom=" + bottom + " leading=" + leading;
        }
    }

    /** Float font metrics; same fields, same reason. */
    public static class FontMetrics {
        public float top;
        public float ascent;
        public float descent;
        public float bottom;
        public float leading;

        public FontMetrics() {}
    }

    /** Stroke corner style. */
    public static final class Join {
        public static final Join MITER = new Join("MITER", 0);
        public static final Join ROUND = new Join("ROUND", 1);
        public static final Join BEVEL = new Join("BEVEL", 2);

        private final String mName;
        private final int mValue;

        private Join(String name, int value) {
            mName = name;
            mValue = value;
        }

        public int nativeInt() { return mValue; }
        public String name() { return mName; }
        public int ordinal() { return mValue; }
        public static Join[] values() { return new Join[] { MITER, ROUND, BEVEL }; }

        @Override
        public String toString() { return mName; }
    }


    public enum Style {
        FILL(0),
        STROKE(1),
        FILL_AND_STROKE(2);

        Style(int ni) { nativeInt = ni; }
        final int nativeInt;
    }

    public enum Align {
        LEFT(0),
        CENTER(1),
        RIGHT(2);

        Align(int ni) { nativeInt = ni; }
        final int nativeInt;
    }

    private Style mEnumStyle = Style.FILL;
    private Align mEnumAlign = Align.LEFT;
    private Cap mCap = Cap.BUTT;
    private Join mJoin = Join.MITER;
    private Shader mShader = null;
    private Xfermode mXfermode = null;

    public void setStyle(Style style) {
        mEnumStyle = style != null ? style : Style.FILL;
        mStyle = mEnumStyle.nativeInt;
    }

    public Style getStyleEnum() {
        return mEnumStyle;
    }

    public void setTextAlign(Align align) {
        mEnumAlign = align != null ? align : Align.LEFT;
        mTextAlign = mEnumAlign.nativeInt;
    }

    public Align getTextAlignEnum() {
        return mEnumAlign;
    }

    public void setStrokeCap(Cap cap) {
        mCap = cap != null ? cap : Cap.BUTT;
    }

    public Cap getStrokeCap() {
        return mCap;
    }

    public void setStrokeJoin(Join join) {
        mJoin = join != null ? join : Join.MITER;
    }

    public Join getStrokeJoin() {
        return mJoin;
    }

    public Shader setShader(Shader shader) {
        mShader = shader;
        return shader;
    }

    public Shader getShader() {
        return mShader;
    }

    public Xfermode setXfermode(Xfermode xfermode) {
        mXfermode = xfermode;
        mBlendMode = null;
        return xfermode;
    }

    public Xfermode getXfermode() {
        return mXfermode;
    }

    public void setBlendMode(BlendMode blendmode) {
        mBlendMode = blendmode;
        mXfermode = null;
    }

    public BlendMode getBlendMode() {
        return mBlendMode;
    }

    public void getTextBounds(String text, int start, int end, Rect bounds) {
        if (text == null) throw new IllegalArgumentException("text is null");
        if (bounds == null) throw new NullPointerException("need bounds Rect");
        if ((start | end | (end - start) | (text.length() - end)) < 0) {
            throw new IndexOutOfBoundsException();
        }
        float width = start == end ? 0f : measureText(text, start, end);
        float[] m = loadMetrics();
        bounds.set(0, Math.round(m[1]), Math.round(width), Math.round(m[2]));
    }

    public void getTextBounds(CharSequence text, int start, int end, Rect bounds) {
        if (text == null) throw new IllegalArgumentException("text is null");
        if (bounds == null) throw new NullPointerException("need bounds Rect");
        if ((start | end | (end - start) | (text.length() - end)) < 0) {
            throw new IndexOutOfBoundsException();
        }
        getTextBounds(text.subSequence(start, end).toString(), 0, end - start, bounds);
    }

    public void getTextBounds(char[] text, int index, int count, Rect bounds) {
        if (text == null) throw new IllegalArgumentException("text is null");
        if (bounds == null) throw new NullPointerException("need bounds Rect");
        if ((index | count) < 0 || index + count > text.length) {
            throw new ArrayIndexOutOfBoundsException();
        }
        getTextBounds(new String(text, index, count), 0, count, bounds);
    }

    public int getTextWidths(String text, int start, int end, float[] widths) {
        if (text == null) throw new IllegalArgumentException("text is null");
        if ((start | end | (end - start) | (text.length() - end)) < 0) {
            throw new IndexOutOfBoundsException();
        }
        int count = end - start;
        if (count == 0) return 0;
        if (widths.length < count) throw new ArrayIndexOutOfBoundsException();
        for (int i = 0; i < count; i++) {
            widths[i] = measureText(text, start + i, start + i + 1);
        }
        return count;
    }

    public int getTextWidths(CharSequence text, int start, int end, float[] widths) {
        if (text == null) throw new IllegalArgumentException("text is null");
        if ((start | end | (end - start) | (text.length() - end)) < 0) {
            throw new IndexOutOfBoundsException();
        }
        return getTextWidths(text.subSequence(start, end).toString(), 0, end - start, widths);
    }

    public int getTextWidths(char[] text, int index, int count, float[] widths) {
        if (text == null) throw new IllegalArgumentException("text is null");
        if ((index | count) < 0 || index + count > text.length) {
            throw new ArrayIndexOutOfBoundsException();
        }
        return getTextWidths(new String(text, index, count), 0, count, widths);
    }

    public int getTextWidths(String text, float[] widths) {
        return getTextWidths(text, 0, text != null ? text.length() : 0, widths);
    }
}
