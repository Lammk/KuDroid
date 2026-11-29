package android.graphics;

/**
 * Implement android.graphics.Canvas with direct C++ Metal Native Canvas connection.
 */
public class Canvas {
    private Bitmap mBitmap;
    private int mWidth;
    private int mHeight;
    private float mTranslateX = 0.0f;
    private float mTranslateY = 0.0f;
    private float mScaleX = 1.0f;
    private float mScaleY = 1.0f;
    // Group alpha applied to every primitive; saveLayerAlpha() multiplies into it.
    private float mAlpha = 1.0f;
    private boolean mHasNonAxisTransform;
    // Device-space clip rectangle; clipping is axis aligned only.
    private boolean mHasClip;
    private float mClipLeft, mClipTop, mClipRight, mClipBottom;
    // Inside a layer composited with zero alpha: drawing has no visible effect.
    private boolean mSuppressed;
    private final java.util.ArrayList<float[]> mStack = new java.util.ArrayList<>();

    // Offscreen layers of a bitmap-backed canvas, innermost last; buffers are reused per depth.
    private int mLayerCount;
    private int[] mLayerLevels;
    private int[] mLayerInfo;  // per layer: left, top, right, bottom, alpha, mode, filterColor, filterMode
    private Bitmap[] mLayerTargets;
    private Bitmap[] mLayerPool;

    // Paint state of the primitive being drawn, set by preparePaint().
    private int mFillMode = -1;
    private Shader mFillShader;
    private int mFillShaderAlpha;
    private int mFillFilterColor;
    private int mFillFilterMode = -1;
    private float[] mShaderParams;
    private float[] mMatrixValues;

    public static final int ALL_SAVE_FLAG = 31;
    public static final int MATRIX_SAVE_FLAG = 1;
    public static final int CLIP_SAVE_FLAG = 2;
    public static final int HAS_ALPHA_LAYER_SAVE_FLAG = 4;
    public static final int FULL_COLOR_LAYER_SAVE_FLAG = 8;
    public static final int CLIP_TO_LAYER_SAVE_FLAG = 16;

    // Native JNI methods connect to C++ Metal Pipeline
    private static native void native_drawColor(int color);
    private static native void native_drawRect(float left, float top, float right, float bottom, int color,
            int style, float strokeWidth);
    private static native void native_setBlendMode(int mode);
    private static native void native_setShader(int kind, float[] params, int[] colors, float[] stops,
            int[] texels, int texWidth, int texHeight, int tiles, int alpha, int filterColor, int filterMode);
    private static native int native_saveLayer(float left, float top, float right, float bottom,
            boolean bounded, int alpha, int mode);
    private static native void native_drawText(String text, float x, float y, int color, float textSize);
    private static native void native_drawBitmapText(int[] pixels, int width, int height,
            String text, float x, float y, int color, float textSize,
            float shadowRadius, float shadowDx, float shadowDy, int shadowColor);
    private static native void native_drawBitmap(int[] pixels, int width, int height, float x, float y,
            int alpha, int filterColor, int filterMode, boolean alphaMask, int maskColor);
    private static native void native_drawBitmapRegion(int[] pixels, int srcW, int srcH,
            int srcX, int srcY, int subW, int subH, float dstX, float dstY, float dstW, float dstH,
            int alpha, int filterColor, int filterMode, boolean alphaMask, int maskColor);
    private static native void native_flush();
    private static native int native_filterColor(int pixel, int color, int mode);
    private static native void native_blitBitmap(int[] target, int targetWidth, int targetHeight,
            int[] source, int sourceWidth, int sourceHeight, int srcX, int srcY, int srcWidth, int srcHeight,
            float dstX, float dstY, float dstWidth, float dstHeight,
            int clipLeft, int clipTop, int clipRight, int clipBottom, int alpha, int filterColor, int filterMode,
            int mode, boolean alphaMask, int maskColor);

    private static native void native_drawRoundRect(float left, float top, float right, float bottom,
            float rx, float ry, int color, int style, float strokeWidth);
    private static native void native_drawCircle(float cx, float cy, float radius,
            int color, int style, float strokeWidth);
    private static native void native_drawOval(float left, float top, float right, float bottom,
            int color, int style, float strokeWidth);
    private static native void native_drawArc(float left, float top, float right, float bottom,
            float startAngle, float sweepAngle, boolean useCenter,
            int color, int style, float strokeWidth);
    private static native void native_drawLine(float x0, float y0, float x1, float y1,
            int color, float strokeWidth);
    private static native void native_drawPath(byte[] verbs, int verbCount, float[] coords, int coordCount,
            int color, int style, float strokeWidth, boolean evenOdd);

    private static native int native_save();
    private static native void native_restore();
    private static native void native_restoreToCount(int saveCount);
    private static native void native_translate(float dx, float dy);
    private static native void native_scale(float sx, float sy);
    private static native void native_rotate(float deg);
    private static native void native_concat(float a, float b, float c, float d, float tx, float ty);
    private static native void native_clipRect(float left, float top, float right, float bottom);

    // Real surface size, set by kudroid_set_metal_layer from the CAMetalLayer.
    // These used to be hardcoded to 1080x1920, so on any other screen the layout was
    // computed for the wrong extent and everything past the real width was clipped.
    private static native int native_getSurfaceWidth();
    private static native int native_getSurfaceHeight();
    private static native boolean native_isSurfaceReady();

    /** Fallback used only if the native surface has not been bound yet. */
    private static final int DEFAULT_WIDTH = 1080;
    private static final int DEFAULT_HEIGHT = 1920;

    protected Canvas(boolean recording) {
        mWidth = DEFAULT_WIDTH;
        mHeight = DEFAULT_HEIGHT;
    }

    protected void setRecordingExtent(int width, int height) {
        mWidth = Math.max(0, width);
        mHeight = Math.max(0, height);
    }

    public Canvas() {
        int w = DEFAULT_WIDTH;
        int h = DEFAULT_HEIGHT;
        try {
            int nw = native_getSurfaceWidth();
            int nh = native_getSurfaceHeight();
            if (nw > 0 && nh > 0) {
                w = nw;
                h = nh;
            }
        } catch (Throwable ignored) {}
        mWidth = w;
        mHeight = h;
    }

    public Canvas(Bitmap bitmap) {
        this();
        mBitmap = bitmap;
        if (bitmap != null) {
            mWidth = bitmap.getWidth();
            mHeight = bitmap.getHeight();
        }
    }

    public int getWidth() {
        return mWidth;
    }

    public int getHeight() {
        return mHeight;
    }

    /** True only after the host has attached a real framebuffer, not fallback dimensions. */
    public static boolean isSurfaceReady() {
        try {
            return native_isSurfaceReady();
        } catch (Throwable ignored) {
            return false;
        }
    }

    public void drawColor(int color) {
        drawColor(color, 3);
    }

    public void drawColor(int color, PorterDuff.Mode mode) {
        drawColor(color, mode != null ? mode.nativeInt : 3);
    }

    public void drawColor(int color, BlendMode mode) {
        final PorterDuff.Mode pd = BlendMode.blendModeToPorterDuffMode(mode);
        drawColor(color, pd != null ? pd.nativeInt : 3);
    }

    public void drawColor(long color) {
        drawColor(Color.toArgb(color));
    }

    public void drawColor(long color, BlendMode mode) {
        drawColor(Color.toArgb(color), mode);
    }

    /** Fills the clip with |color| using a Porter-Duff mode, as Android does. */
    private void drawColor(int color, int mode) {
        if (mSuppressed) return;
        color = withAlpha(color);
        if (mBitmap != null) {
            if (!mHasClip && mode == 1 || !mHasClip && mode == 0) {
                // Whole-bitmap SRC/CLEAR is a plain overwrite.
                mBitmap.eraseColor(mode == 0 ? 0 : color);
                return;
            }
            if (mode == 3 && (color >>> 24) == 0) return;
            float l = 0, t = 0, r = mWidth, b = mHeight;
            if (mHasClip) {
                l = Math.max(l, mClipLeft);
                t = Math.max(t, mClipTop);
                r = Math.min(r, mClipRight);
                b = Math.min(b, mClipBottom);
            }
            if (r > l && b > t) {
                mBitmap.fillRect((int) Math.floor(l), (int) Math.floor(t), (int) Math.ceil(r),
                        (int) Math.ceil(b), color, mode);
            }
            return;
        }
        try {
            if (mode != 3) native_setBlendMode(mode);
            native_drawColor(color);
            if (mode != 3) native_setBlendMode(3);
        } catch (Throwable t) {}
    }

    public void drawARGB(int a, int r, int g, int b) {
        drawColor((a << 24) | (r << 16) | (g << 8) | b);
    }

    public void drawRGB(int r, int g, int b) {
        drawColor(0xFF000000 | (r << 16) | (g << 8) | b);
    }

    /** Fills the whole clip, which under a transform is not the 0..width rectangle in user space. */
    public void drawPaint(Paint paint) {
        if (mBitmap != null && !mHasNonAxisTransform && mScaleX != 0f && mScaleY != 0f) {
            float l = 0, t = 0, r = mWidth, b = mHeight;
            if (mHasClip) {
                l = Math.max(l, mClipLeft);
                t = Math.max(t, mClipTop);
                r = Math.min(r, mClipRight);
                b = Math.min(b, mClipBottom);
            }
            drawRect((l - mTranslateX) / mScaleX, (t - mTranslateY) / mScaleY,
                    (r - mTranslateX) / mScaleX, (b - mTranslateY) / mScaleY, paint);
            return;
        }
        drawRect(0, 0, mWidth, mHeight, paint);
    }

    // ---- state: save/restore, translate/scale, clip

    private float[] snapshot() {
        return new float[] {mTranslateX, mTranslateY, mScaleX, mScaleY, mHasClip ? 1f : 0f,
                mClipLeft, mClipTop, mClipRight, mClipBottom, mAlpha,
                mHasNonAxisTransform ? 1f : 0f, mSuppressed ? 1f : 0f};
    }

    public int save() {
        final int count = mStack.size() + 1;
        mStack.add(snapshot());
        if (mBitmap == null) {
            try {
                native_save();
            } catch (Throwable ignored) {}
        }
        return count;
    }

    public int save(int saveFlags) {
        return save();
    }

    public int saveLayer(RectF bounds, Paint paint) {
        return saveLayer(bounds, paint, ALL_SAVE_FLAG);
    }

    public int saveLayer(RectF bounds, Paint paint, int saveFlags) {
        return bounds == null ? saveLayer(0, 0, 0, 0, false, paint)
                : saveLayer(bounds.left, bounds.top, bounds.right, bounds.bottom, true, paint);
    }

    public int saveLayer(float left, float top, float right, float bottom, Paint paint) {
        return saveLayer(left, top, right, bottom, true, paint);
    }

    public int saveLayer(float left, float top, float right, float bottom, Paint paint, int saveFlags) {
        return saveLayer(left, top, right, bottom, true, paint);
    }

    public int saveLayerAlpha(RectF bounds, int alpha) {
        return saveLayerAlpha(bounds, alpha, ALL_SAVE_FLAG);
    }

    public int saveLayerAlpha(RectF bounds, int alpha, int saveFlags) {
        return bounds == null ? saveLayerAlpha(0, 0, 0, 0, false, alpha)
                : saveLayerAlpha(bounds.left, bounds.top, bounds.right, bounds.bottom, true, alpha);
    }

    public int saveLayerAlpha(float left, float top, float right, float bottom, int alpha) {
        return saveLayerAlpha(left, top, right, bottom, true, alpha);
    }

    public int saveLayerAlpha(float left, float top, float right, float bottom, int alpha, int saveFlags) {
        return saveLayerAlpha(left, top, right, bottom, true, alpha);
    }

    /**
     * An alpha-only layer scales each primitive drawn inside instead of compositing offscreen;
     * views with alpha use this on every frame. Zero alpha suppresses drawing entirely.
     */
    private int saveLayerAlpha(float left, float top, float right, float bottom, boolean bounded, int alpha) {
        alpha = Math.max(0, Math.min(255, alpha));
        final int count = save();
        if (alpha == 0) mSuppressed = true;
        else mAlpha *= alpha / 255f;
        return count;
    }

    private int saveLayer(float left, float top, float right, float bottom, boolean bounded, Paint paint) {
        if (paint == null) return saveLayerInternal(left, top, right, bottom, bounded, 255, 3, 0, -1);
        final ColorFilter filter = paint.getColorFilter();
        return saveLayerInternal(left, top, right, bottom, bounded, paint.getAlpha(), blendMode(paint),
                filterColor(filter), filterMode(filter));
    }

    /**
     * Opens an offscreen layer that the matching restore composites with |alpha|, the
     * Porter-Duff |mode| and a colour filter, so blend modes drawn inside only see the
     * layer's own content. Empty or absent bounds mean the current clip.
     */
    private int saveLayerInternal(float left, float top, float right, float bottom, boolean bounded,
                                  int alpha, int mode, int filterColor, int filterMode) {
        if (bounded && (right <= left || bottom <= top)) bounded = false;
        final int count = mStack.size() + 1;
        if (mSuppressed || (alpha == 0 && mode == 3 && filterMode < 0)) {
            // A source-over layer with zero alpha leaves the destination unchanged.
            mStack.add(snapshot());
            mSuppressed = true;
            if (mBitmap == null) {
                try {
                    native_save();
                } catch (Throwable ignored) {}
            }
            return count;
        }
        if (mBitmap == null) {
            mStack.add(snapshot());
            boolean layered = false;
            try {
                layered = native_saveLayer(left, top, right, bottom, bounded,
                        Math.round(alpha * mAlpha), mode) != 0;
            } catch (Throwable ignored) {}
            if (layered) {
                // The layer applies the group alpha once when composited.
                mAlpha = 1f;
            } else {
                // No offscreen support: keep the group alpha and drop masks that need a layer.
                mAlpha *= alpha / 255f;
            }
            return count;
        }
        // Bitmap-backed canvas: draw into a cleared offscreen bitmap of the same size.
        mStack.add(snapshot());
        pushBitmapLayer(count, Math.round(alpha * mAlpha), mode, filterColor, filterMode);
        mAlpha = 1f;
        return count;
    }

    private void pushBitmapLayer(int level, int alpha, int mode, int filterColor, int filterMode) {
        final int depth = mLayerCount;
        if (mLayerLevels == null || depth == mLayerLevels.length) {
            final int size = depth == 0 ? 4 : depth * 2;
            mLayerLevels = java.util.Arrays.copyOf(mLayerLevels == null ? new int[0] : mLayerLevels, size);
            mLayerInfo = java.util.Arrays.copyOf(mLayerInfo == null ? new int[0] : mLayerInfo, size * 8);
            mLayerTargets = java.util.Arrays.copyOf(mLayerTargets == null ? new Bitmap[0] : mLayerTargets, size);
            mLayerPool = java.util.Arrays.copyOf(mLayerPool == null ? new Bitmap[0] : mLayerPool, size);
        }
        // Composite only the clipped area, which is all the layer can receive.
        int l = 0, t = 0, r = mWidth, b = mHeight;
        if (mHasClip) {
            l = Math.max(l, (int) Math.floor(mClipLeft));
            t = Math.max(t, (int) Math.floor(mClipTop));
            r = Math.min(r, (int) Math.ceil(mClipRight));
            b = Math.min(b, (int) Math.ceil(mClipBottom));
        }
        Bitmap layer = mLayerPool[depth];
        if (layer == null || layer.getWidth() != mWidth || layer.getHeight() != mHeight || layer.isRecycled()) {
            layer = Bitmap.createBitmap(mWidth, mHeight, Bitmap.Config.ARGB_8888);
            mLayerPool[depth] = layer;
        } else if (r > l && b > t) {
            // Only the clipped area is drawn into and composited back.
            layer.fillRect(l, t, r, b, 0, 1);
        }
        mLayerLevels[depth] = level;
        final int base = depth * 8;
        mLayerInfo[base] = l;
        mLayerInfo[base + 1] = t;
        mLayerInfo[base + 2] = r;
        mLayerInfo[base + 3] = b;
        mLayerInfo[base + 4] = alpha;
        mLayerInfo[base + 5] = mode;
        mLayerInfo[base + 6] = filterColor;
        mLayerInfo[base + 7] = filterMode;
        mLayerTargets[depth] = mBitmap;
        mLayerCount = depth + 1;
        mBitmap = layer;
    }

    /** Composites the innermost bitmap layer into the bitmap it replaced. */
    private void popBitmapLayer() {
        final int depth = --mLayerCount;
        final Bitmap layer = mBitmap;
        final Bitmap target = mLayerTargets[depth];
        mLayerTargets[depth] = null;
        mBitmap = target;
        final int base = depth * 8;
        final int l = mLayerInfo[base], t = mLayerInfo[base + 1];
        final int r = mLayerInfo[base + 2], b = mLayerInfo[base + 3];
        if (r <= l || b <= t || target == null || target.isRecycled()) return;
        native_blitBitmap(target.getPixels(), mWidth, mHeight, layer.getPixels(), mWidth, mHeight,
                l, t, r - l, b - t, l, t, r - l, b - t, l, t, r, b,
                mLayerInfo[base + 4], mLayerInfo[base + 6], mLayerInfo[base + 7], mLayerInfo[base + 5],
                false, 0);
    }

    /** Applies the group alpha to an ARGB colour. */
    private int withAlpha(int color) {
        if (mAlpha >= 1f) return color;
        final int a = Math.round(((color >>> 24) & 0xFF) * mAlpha);
        return (a << 24) | (color & 0x00FFFFFF);
    }

    public int getSaveCount() {
        return mStack.size() + 1;
    }

    private static int filterMode(ColorFilter filter) {
        PorterDuff.Mode mode = null;
        if (filter instanceof PorterDuffColorFilter) mode = ((PorterDuffColorFilter) filter).getMode();
        else if (filter instanceof BlendModeColorFilter)
            mode = BlendMode.blendModeToPorterDuffMode(((BlendModeColorFilter) filter).getMode());
        return mode == null ? -1 : mode.nativeInt;
    }
    private static int filterColor(ColorFilter filter) {
        if (filter instanceof PorterDuffColorFilter) return ((PorterDuffColorFilter) filter).getColor();
        if (filter instanceof BlendModeColorFilter) return ((BlendModeColorFilter) filter).getColor();
        return 0;
    }
    private int paintColor(Paint paint) {
        int color = paint == null ? 0xffffffff : paint.getColor();
        ColorFilter filter = paint == null ? null : paint.getColorFilter();
        int mode = filterMode(filter);
        if (mode >= 0) color = native_filterColor(color, filterColor(filter), mode);
        return withAlpha(color);
    }

    /** Porter-Duff mode of the paint; source-over (3) when unset or not representable. */
    private static int blendMode(Paint paint) {
        if (paint == null) return 3;
        final BlendMode blend = paint.getBlendMode();
        if (blend != null) {
            final PorterDuff.Mode mode = BlendMode.blendModeToPorterDuffMode(blend);
            return mode != null ? mode.nativeInt : 3;
        }
        final Xfermode xfer = paint.getXfermode();
        if (xfer instanceof PorterDuffXfermode) return ((PorterDuffXfermode) xfer).mode.nativeInt;
        return 3;
    }

    /** Modes that change the destination even where the source is transparent. */
    private static boolean modeAffectsTransparent(int mode) {
        return mode == 0 || mode == 1 || mode == 5 || mode == 6 || mode == 7 || mode == 10;
    }

    /**
     * Records the paint's blend mode and shader for the primitive about to be drawn and returns
     * false when the primitive cannot change any pixel. Native canvases get the state pushed;
     * clearPaint() must follow the draw call.
     */
    private boolean preparePaint(Paint paint, int color) {
        if (mSuppressed) return false;
        mFillMode = blendMode(paint);
        mFillShader = null;
        final Shader shader = paint != null ? paint.getShader() : null;
        final boolean shaded = shader != null && shader.nativeKind() != Shader.KIND_NONE;
        if (shaded) {
            mFillShader = shader;
            // The shader supplies colour; the paint contributes alpha and the colour filter.
            mFillShaderAlpha = Math.round((paint.getAlpha()) * mAlpha);
            final ColorFilter filter = paint.getColorFilter();
            mFillFilterColor = filterColor(filter);
            mFillFilterMode = filterMode(filter);
        } else if ((color >>> 24) == 0 && !modeAffectsTransparent(mFillMode)) {
            return false;
        }
        if (mBitmap == null && (mFillMode != 3 || shaded)) {
            try {
                if (mFillMode != 3) native_setBlendMode(mFillMode);
                if (shaded) {
                    final Bitmap texture = shaderTexture(shader);
                    native_setShader(shader.nativeKind(), shaderParams(shader, false), shader.nativeColors(),
                            shader.nativePositions(), texture != null ? texture.getPixels() : null,
                            texture != null ? texture.getWidth() : 0, texture != null ? texture.getHeight() : 0,
                            shader.nativeTiles(), mFillShaderAlpha, mFillFilterColor, mFillFilterMode);
                }
            } catch (Throwable ignored) {}
        }
        return true;
    }

    private void clearPaint() {
        if (mBitmap == null && (mFillMode != 3 || mFillShader != null)) {
            try {
                if (mFillMode != 3) native_setBlendMode(3);
                if (mFillShader != null) {
                    native_setShader(Shader.KIND_NONE, null, null, null, null, 0, 0, 0, 0, 0, -1);
                }
            } catch (Throwable ignored) {}
        }
        mFillMode = -1;
        mFillShader = null;
    }

    private static Bitmap shaderTexture(Shader shader) {
        return shader instanceof BitmapShader ? ((BitmapShader) shader).mBitmap : null;
    }

    /**
     * Geometry plus the affine map into shader space: from device pixels for bitmap canvases,
     * from user space for the native canvas (which applies its own transform).
     */
    private float[] shaderParams(Shader shader, boolean fromDevice) {
        if (mShaderParams == null) {
            mShaderParams = new float[10];
            mMatrixValues = new float[9];
        }
        final float[] p = mShaderParams;
        p[0] = p[1] = p[2] = p[3] = 0f;
        shader.nativeGeometry(p);
        // Shader space -> user space is the local matrix; invert it for the lookup.
        double a = 1, b = 0, c = 0, d = 0, e = 1, f = 0;
        final Matrix local = shader.localMatrix();
        if (local != null) {
            local.getValues(mMatrixValues);
            final float[] v = mMatrixValues;
            final double det = (double) v[0] * v[4] - (double) v[1] * v[3];
            if (Math.abs(det) > 1e-12) {
                a = v[4] / det;
                b = -v[1] / det;
                d = -v[3] / det;
                e = v[0] / det;
                c = -(a * v[2] + b * v[5]);
                f = -(d * v[2] + e * v[5]);
            }
        }
        if (fromDevice) {
            // Device -> user: undo the canvas scale and translation.
            final double sx = mScaleX == 0f ? 1 : 1.0 / mScaleX, sy = mScaleY == 0f ? 1 : 1.0 / mScaleY;
            final double tx = -mTranslateX * sx, ty = -mTranslateY * sy;
            final double na = a * sx, nb = b * sy, nc = a * tx + b * ty + c;
            final double nd = d * sx, ne = e * sy, nf = d * tx + e * ty + f;
            a = na; b = nb; c = nc; d = nd; e = ne; f = nf;
        }
        p[4] = (float) a;
        p[5] = (float) b;
        p[6] = (float) c;
        p[7] = (float) d;
        p[8] = (float) e;
        p[9] = (float) f;
        return p;
    }

    public void restore() {
        if (mStack.isEmpty()) return;
        final int level = mStack.size();
        final float[] s = mStack.remove(level - 1);
        if (mLayerCount > 0 && mLayerLevels[mLayerCount - 1] == level) popBitmapLayer();
        mTranslateX = s[0];
        mTranslateY = s[1];
        mScaleX = s[2];
        mScaleY = s[3];
        mHasClip = s[4] != 0f;
        mClipLeft = s[5];
        mClipTop = s[6];
        mClipRight = s[7];
        mClipBottom = s[8];
        mAlpha = s[9];
        mHasNonAxisTransform = s[10] != 0f;
        mSuppressed = s[11] != 0f;
        if (mBitmap == null) {
            try {
                native_restore();
            } catch (Throwable ignored) {}
        }
    }

    public void restoreToCount(int saveCount) {
        if (saveCount < 1) saveCount = 1;
        while (mStack.size() >= saveCount) {
            restore();
        }
    }

    public void translate(float dx, float dy) {
        mTranslateX += dx * mScaleX;
        mTranslateY += dy * mScaleY;
        if (mBitmap == null) {
            try {
                native_translate(dx, dy);
            } catch (Throwable ignored) {}
        }
    }

    public void scale(float sx, float sy) {
        mScaleX *= sx;
        mScaleY *= sy;
        if (mBitmap == null) {
            try {
                native_scale(sx, sy);
            } catch (Throwable ignored) {}
        }
    }

    public final void scale(float sx, float sy, float px, float py) {
        translate(px, py);
        scale(sx, sy);
        translate(-px, -py);
    }

    public void rotate(float degrees) {
        if (degrees != 0f) mHasNonAxisTransform = true;
        if (mBitmap == null) {
            try {
                native_rotate(degrees);
            } catch (Throwable ignored) {}
        }
    }

    public final void rotate(float degrees, float px, float py) {
        translate(px, py);
        rotate(degrees);
        translate(-px, -py);
    }

    public void skew(float sx, float sy) {
        if (sx != 0f || sy != 0f) mHasNonAxisTransform = true;
    }

    public void concat(Matrix matrix) {
        if (matrix == null) return;
        final float[] v = new float[9];
        matrix.getValues(v);
        mTranslateX += v[Matrix.MTRANS_X] * mScaleX;
        mTranslateY += v[Matrix.MTRANS_Y] * mScaleY;
        mScaleX *= v[Matrix.MSCALE_X];
        mScaleY *= v[Matrix.MSCALE_Y];
        if (v[Matrix.MSKEW_X] != 0f || v[Matrix.MSKEW_Y] != 0f) {
            mHasNonAxisTransform = true;
        }
        if (mBitmap == null) {
            try {
                native_concat(v[0], v[3], v[1], v[4], v[2], v[5]);
            } catch (Throwable ignored) {}
        }
    }

    public void setMatrix(Matrix matrix) {
        mTranslateX = 0f;
        mTranslateY = 0f;
        mScaleX = 1f;
        mScaleY = 1f;
        mHasNonAxisTransform = false;
        if (matrix != null && !matrix.isIdentity()) {
            concat(matrix);
        }
    }

    public void getMatrix(Matrix ctm) {
        ctm.setScale(mScaleX, mScaleY);
        ctm.postTranslate(mTranslateX, mTranslateY);
    }

    public final Matrix getMatrix() {
        final Matrix m = new Matrix();
        getMatrix(m);
        return m;
    }

    public boolean clipRect(float left, float top, float right, float bottom) {
        final float l = left * mScaleX + mTranslateX;
        final float t = top * mScaleY + mTranslateY;
        final float r = right * mScaleX + mTranslateX;
        final float b = bottom * mScaleY + mTranslateY;
        if (!mHasClip) {
            mHasClip = true;
            mClipLeft = l;
            mClipTop = t;
            mClipRight = r;
            mClipBottom = b;
        } else {
            mClipLeft = Math.max(mClipLeft, l);
            mClipTop = Math.max(mClipTop, t);
            mClipRight = Math.min(mClipRight, r);
            mClipBottom = Math.min(mClipBottom, b);
        }
        if (mBitmap == null) {
            try {
                native_clipRect(left, top, right, bottom);
            } catch (Throwable ignored) {}
        }
        return mClipRight > mClipLeft && mClipBottom > mClipTop;
    }

    public boolean clipRect(float left, float top, float right, float bottom, Region.Op op) {
        return op == Region.Op.INTERSECT || op == Region.Op.REPLACE
                ? clipRect(left, top, right, bottom) : true;
    }

    public boolean clipRect(int left, int top, int right, int bottom) {
        return clipRect((float) left, (float) top, (float) right, (float) bottom);
    }

    public boolean clipRect(Rect rect) {
        return clipRect(rect.left, rect.top, rect.right, rect.bottom);
    }

    public boolean clipRect(Rect rect, Region.Op op) {
        return clipRect(rect.left, rect.top, rect.right, rect.bottom, op);
    }

    public boolean clipRect(RectF rect) {
        return clipRect(rect.left, rect.top, rect.right, rect.bottom);
    }

    public boolean clipRect(RectF rect, Region.Op op) {
        return clipRect(rect.left, rect.top, rect.right, rect.bottom, op);
    }

    public boolean clipOutRect(RectF rect) { return true; }
    public boolean clipOutRect(Rect rect) { return true; }
    public boolean clipOutRect(float left, float top, float right, float bottom) { return true; }
    public boolean clipOutRect(int left, int top, int right, int bottom) { return true; }

    /** A path clip is reduced to the path's bounds. */
    public boolean clipPath(Path path) {
        final RectF b = new RectF();
        path.computeBounds(b, true);
        return clipRect(b);
    }

    public boolean clipPath(Path path, Region.Op op) {
        return op == Region.Op.INTERSECT || op == Region.Op.REPLACE ? clipPath(path) : true;
    }

    public boolean getClipBounds(Rect bounds) {
        if (!mHasClip) {
            bounds.set(0, 0, mWidth, mHeight);
            return true;
        }
        bounds.set((int) ((mClipLeft - mTranslateX) / mScaleX), (int) ((mClipTop - mTranslateY) / mScaleY),
                (int) ((mClipRight - mTranslateX) / mScaleX), (int) ((mClipBottom - mTranslateY) / mScaleY));
        return !bounds.isEmpty();
    }

    public final Rect getClipBounds() {
        final Rect r = new Rect();
        getClipBounds(r);
        return r;
    }

    public boolean quickReject(RectF rect) {
        return rect != null && quickReject(rect.left, rect.top, rect.right, rect.bottom);
    }

    public boolean quickReject(float left, float top, float right, float bottom) {
        if (mHasNonAxisTransform || !mHasClip || mScaleX <= 0f || mScaleY <= 0f) return false;
        final float l = left * mScaleX + mTranslateX;
        final float t = top * mScaleY + mTranslateY;
        final float r = right * mScaleX + mTranslateX;
        final float b = bottom * mScaleY + mTranslateY;
        return l >= r || t >= b
                || r <= mClipLeft || l >= mClipRight
                || b <= mClipTop || t >= mClipBottom;
    }

    public boolean quickReject(Path path) { return false; }

    public boolean isHardwareAccelerated() { return false; }
    public boolean isOpaque() { return false; }
    public int getDensity() { return 160; }
    public void setDensity(int density) {}
    /** Retargets the canvas; like Android this resets the matrix, clip and save stack. */
    public void setBitmap(Bitmap bitmap) {
        while (mLayerCount > 0) mLayerTargets[--mLayerCount] = null;
        mStack.clear();
        mTranslateX = mTranslateY = 0f;
        mScaleX = mScaleY = 1f;
        mAlpha = 1f;
        mHasNonAxisTransform = false;
        mHasClip = false;
        mSuppressed = false;
        mBitmap = bitmap;
        if (bitmap != null) {
            mWidth = bitmap.getWidth();
            mHeight = bitmap.getHeight();
        }
    }
    public void enableZ() {}
    public void disableZ() {}

    // ---- drawing

    /**
     * Fills a device-space rectangle of a bitmap canvas, honouring the clip and the paint state
     * prepared by preparePaint(); |color| already includes the group alpha.
     */
    private void fillDevice(float l, float t, float r, float b, int color) {
        final int mode = mFillMode;
        if (mFillShader == null && (color >>> 24) == 0 && !modeAffectsTransparent(mode)) return;
        if (mHasClip) {
            l = Math.max(l, mClipLeft);
            t = Math.max(t, mClipTop);
            r = Math.min(r, mClipRight);
            b = Math.min(b, mClipBottom);
        }
        if (r <= l || b <= t) return;
        if (mBitmap != null) {
            final int il = Math.max(0, (int) l), it = Math.max(0, (int) t);
            final int ir = Math.min(mWidth, (int) r), ib = Math.min(mHeight, (int) b);
            if (mFillShader != null) {
                final Shader s = mFillShader;
                mBitmap.shadeRect(il, it, ir, ib, mode, s.nativeKind(), shaderParams(s, true),
                        s.nativeColors(), s.nativePositions(), shaderTexture(s), s.nativeTiles(),
                        mFillShaderAlpha, mFillFilterColor, mFillFilterMode);
            } else {
                mBitmap.fillRect(il, it, ir, ib, color, mode);
            }
            return;
        }
        try {
            native_drawRect(l, t, r, b, color, 0, 1f);
        } catch (Throwable ignored) {}
    }

    public void drawRect(float left, float top, float right, float bottom, Paint paint) {
        final int color = paintColor(paint);
        if (!preparePaint(paint, color)) return;
        try {
            if (mBitmap != null) {
                if (paint != null && paint.getStyleInt() == Paint.STYLE_STROKE) {
                    final Path outline = new Path();
                    outline.addRect(left, top, right, bottom, Path.Direction.CW);
                    strokeFlattened(outline, Math.max(1f, paint.getStrokeWidth()), color);
                    return;
                }
                float l = left * mScaleX + mTranslateX, r = right * mScaleX + mTranslateX;
                float t = top * mScaleY + mTranslateY, b = bottom * mScaleY + mTranslateY;
                fillDevice(Math.min(l, r), Math.min(t, b), Math.max(l, r), Math.max(t, b), color);
                return;
            }
            try {
                final int style = paint != null ? paint.getStyleInt() : Paint.STYLE_FILL;
                final float strokeWidth = paint != null ? Math.max(1f, paint.getStrokeWidth()) : 1f;
                native_drawRect(left, top, right, bottom, color, style, strokeWidth);
            } catch (Throwable ignored) {}
        } finally {
            clearPaint();
        }
    }

    public void drawRect(Rect rect, Paint paint) {
        if (rect != null) {
            drawRect(rect.left, rect.top, rect.right, rect.bottom, paint);
        }
    }

    public void drawRect(RectF rect, Paint paint) {
        if (rect != null) {
            drawRect(rect.left, rect.top, rect.right, rect.bottom, paint);
        }
    }

    /** Rounded corners are built from horizontal strips whose width follows the corner arc. */
    public void drawRoundRect(float left, float top, float right, float bottom, float rx, float ry,
            Paint paint) {
        final int color = paintColor(paint);
        if (mBitmap == null) {
            if (!preparePaint(paint, color)) return;
            try {
                int style = (paint != null) ? paint.getStyleInt() : 0;
                float strokeWidth = (paint != null) ? Math.max(1f, paint.getStrokeWidth()) : 1f;
                native_drawRoundRect(left, top, right, bottom, rx, ry, color, style, strokeWidth);
            } catch (Throwable ignored) {
            } finally {
                clearPaint();
            }
            return;
        }
        if (blendMode(paint) != 3 || (paint != null && paint.getShader() != null)
                || (paint != null && paint.getStyleInt() != Paint.STYLE_FILL)) {
            // Overlapping strips would apply a non-source-over mode twice; use one path fill.
            final Path shape = new Path();
            shape.addRoundRect(left, top, right, bottom, rx, ry, Path.Direction.CW);
            drawPath(shape, paint);
            return;
        }
        if ((color >>> 24) == 0 || mSuppressed) return;
        final float w = right - left;
        final float h = bottom - top;
        rx = Math.min(rx, w / 2f);
        ry = Math.min(ry, h / 2f);
        if (rx <= 0f || ry <= 0f || ry > 200f) {
            drawRect(left, top, right, bottom, paint);
            return;
        }
        final int strips = Math.max(1, (int) Math.ceil(ry));
        final float step = ry / strips;
        for (int i = 0; i < strips; i++) {
            final float dy = ry - (i + 0.5f) * step;
            final float inset = rx - rx * (float) Math.sqrt(Math.max(0f, 1f - (dy * dy) / (ry * ry)));
            drawRect(left + inset, top + i * step, right - inset, top + (i + 1) * step, paint);
            drawRect(left + inset, bottom - (i + 1) * step, right - inset, bottom - i * step, paint);
        }
        drawRect(left, top + ry, right, bottom - ry, paint);
    }

    public void drawRoundRect(RectF rect, float rx, float ry, Paint paint) {
        if (rect != null) drawRoundRect(rect.left, rect.top, rect.right, rect.bottom, rx, ry, paint);
    }

    public void drawOval(RectF oval, Paint paint) {
        if (oval != null) drawOval(oval.left, oval.top, oval.right, oval.bottom, paint);
    }

    public void drawOval(float left, float top, float right, float bottom, Paint paint) {
        final int color = paintColor(paint);
        if (mBitmap == null) {
            if (!preparePaint(paint, color)) return;
            try {
                int style = (paint != null) ? paint.getStyleInt() : 0;
                float strokeWidth = (paint != null) ? Math.max(1f, paint.getStrokeWidth()) : 1f;
                native_drawOval(left, top, right, bottom, color, style, strokeWidth);
            } catch (Throwable ignored) {
            } finally {
                clearPaint();
            }
            return;
        }
        drawRoundRect(left, top, right, bottom, (right - left) / 2f, (bottom - top) / 2f, paint);
    }

    public void drawCircle(float cx, float cy, float radius, Paint paint) {
        if (radius <= 0f) return;
        final int color = paintColor(paint);
        if (mBitmap == null) {
            if (!preparePaint(paint, color)) return;
            try {
                int style = (paint != null) ? paint.getStyleInt() : 0;
                float strokeWidth = (paint != null) ? Math.max(1f, paint.getStrokeWidth()) : 1f;
                native_drawCircle(cx, cy, radius, color, style, strokeWidth);
            } catch (Throwable ignored) {
            } finally {
                clearPaint();
            }
            return;
        }
        drawOval(cx - radius, cy - radius, cx + radius, cy + radius, paint);
    }

    public void drawArc(RectF oval, float startAngle, float sweepAngle, boolean useCenter, Paint paint) {
        if (oval != null) {
            drawArc(oval.left, oval.top, oval.right, oval.bottom, startAngle, sweepAngle, useCenter, paint);
        }
    }

    public void drawArc(float left, float top, float right, float bottom, float startAngle,
            float sweepAngle, boolean useCenter, Paint paint) {
        if (sweepAngle == 0f || right <= left || bottom <= top) return;
        final int color = paintColor(paint);
        if (mBitmap == null) {
            if (!preparePaint(paint, color)) return;
            try {
                int style = (paint != null) ? paint.getStyleInt() : 0;
                float strokeWidth = (paint != null) ? Math.max(1f, paint.getStrokeWidth()) : 1f;
                native_drawArc(left, top, right, bottom, startAngle, sweepAngle, useCenter,
                        color, style, strokeWidth);
            } catch (Throwable ignored) {
            } finally {
                clearPaint();
            }
            return;
        }
        final float cx = (left + right) * 0.5f;
        final float cy = (top + bottom) * 0.5f;
        final float rx = (right - left) * 0.5f;
        final float ry = (bottom - top) * 0.5f;
        final float clampedSweep = Math.max(-360f, Math.min(360f, sweepAngle));
        final int steps = Math.max(8, Math.min(64, (int) Math.ceil(Math.abs(clampedSweep) / 6f)));
        final Path p = new Path();
        if (useCenter) p.moveTo(cx, cy);
        for (int i = 0; i <= steps; i++) {
            double rad = Math.toRadians(startAngle + clampedSweep * i / steps);
            float px = cx + (float) Math.cos(rad) * rx;
            float py = cy + (float) Math.sin(rad) * ry;
            if (i == 0 && !useCenter) p.moveTo(px, py);
            else p.lineTo(px, py);
        }
        if (useCenter) p.close();
        drawPath(p, paint);
    }

    /**
     * Fills a path by scanline (no anti-aliasing), or draws its flattened outline as thin
     * quads for stroke styles.
     */
    public void drawPath(Path path, Paint paint) {
        if (path == null || paint == null || path.isEmpty()) return;
        final int color = paintColor(paint);
        if (!preparePaint(paint, color)) return;
        try {
            if (mBitmap == null) {
                try {
                    int style = paint.getStyleInt();
                    float strokeWidth = Math.max(1f, paint.getStrokeWidth());
                    boolean evenOdd = (path.getFillType() == Path.FillType.EVEN_ODD
                            || path.getFillType() == Path.FillType.INVERSE_EVEN_ODD);
                    native_drawPath(path.mVerbs, path.mVerbCount, path.mCoords, path.mCoordCount,
                            color, style, strokeWidth, evenOdd);
                } catch (Throwable ignored) {}
                return;
            }
            final Paint.Style style = paint.getStyle();
            if (style == Paint.Style.FILL || style == Paint.Style.FILL_AND_STROKE) {
                final java.util.ArrayList<Integer> starts = new java.util.ArrayList<Integer>();
                final float[] flat = path.flatten(0.25f, starts, null);
                fillPolygons(flat, starts, path.getFillType() == Path.FillType.EVEN_ODD
                        || path.getFillType() == Path.FillType.INVERSE_EVEN_ODD, color);
            }
            if (style == Paint.Style.STROKE || style == Paint.Style.FILL_AND_STROKE) {
                strokeFlattened(path, Math.max(1f, paint.getStrokeWidth()), color);
            }
        } finally {
            clearPaint();
        }
    }

    private void strokeFlattened(Path path, float width, int color) {
        final java.util.ArrayList<Integer> starts = new java.util.ArrayList<Integer>();
        final java.util.ArrayList<Boolean> closed = new java.util.ArrayList<Boolean>();
        final float[] flat = path.flatten(0.25f, starts, closed);
        final int points = flat.length / 3;
        final float half = width / 2f;
        // One quad per segment, all wound the same way, filled non-zero so they merge.
        final java.util.ArrayList<Float> quads = new java.util.ArrayList<Float>();
        final java.util.ArrayList<Integer> quadStarts = new java.util.ArrayList<Integer>();
        for (int c = 0; c < starts.size(); c++) {
            final int begin = starts.get(c);
            final int end = c + 1 < starts.size() ? starts.get(c + 1) : points;
            final int segments = end - begin - 1 + (closed.get(c) ? 1 : 0);
            for (int i = 0; i < segments; i++) {
                final int a = begin + i;
                final int b = begin + (i + 1 < end - begin ? i + 1 : 0);
                final float x0 = flat[a * 3 + 1], y0 = flat[a * 3 + 2];
                final float x1 = flat[b * 3 + 1], y1 = flat[b * 3 + 2];
                final float dx = x1 - x0, dy = y1 - y0;
                final float len = (float) Math.hypot(dx, dy);
                if (len == 0f) continue;
                final float nx = -dy / len * half, ny = dx / len * half;
                quadStarts.add(quads.size() / 3);
                quads.add(0f); quads.add(x0 + nx); quads.add(y0 + ny);
                quads.add(0f); quads.add(x1 + nx); quads.add(y1 + ny);
                quads.add(0f); quads.add(x1 - nx); quads.add(y1 - ny);
                quads.add(0f); quads.add(x0 - nx); quads.add(y0 - ny);
            }
        }
        final float[] flatQuads = new float[quads.size()];
        for (int i = 0; i < flatQuads.length; i++) flatQuads[i] = quads.get(i);
        fillPolygons(flatQuads, quadStarts, false, color);
    }

    /** Scanline fill of closed polygons given as (length, x, y) triples in user space. */
    private void fillPolygons(float[] flat, java.util.ArrayList<Integer> starts, boolean evenOdd, int color) {
        final int points = flat.length / 3;
        if (points < 3 || starts.isEmpty()) return;
        // Device-space edges.
        final float[] ex0 = new float[points], ey0 = new float[points], ex1 = new float[points], ey1 = new float[points];
        final int[] dir = new int[points];
        int edges = 0;
        float minY = Float.MAX_VALUE, maxY = -Float.MAX_VALUE;
        for (int c = 0; c < starts.size(); c++) {
            final int begin = starts.get(c);
            final int end = c + 1 < starts.size() ? starts.get(c + 1) : points;
            if (end - begin < 2) continue;
            for (int i = begin; i < end; i++) {
                final int j = i + 1 < end ? i + 1 : begin;
                final float x0 = flat[i * 3 + 1] * mScaleX + mTranslateX, y0 = flat[i * 3 + 2] * mScaleY + mTranslateY;
                final float x1 = flat[j * 3 + 1] * mScaleX + mTranslateX, y1 = flat[j * 3 + 2] * mScaleY + mTranslateY;
                minY = Math.min(minY, Math.min(y0, y1));
                maxY = Math.max(maxY, Math.max(y0, y1));
                if (y0 == y1) continue;
                ex0[edges] = x0; ey0[edges] = y0; ex1[edges] = x1; ey1[edges] = y1;
                dir[edges] = y1 > y0 ? 1 : -1;
                edges++;
            }
        }
        if (edges == 0) return;
        int yStart = (int) Math.floor(minY);
        int yEnd = (int) Math.ceil(maxY);
        yStart = Math.max(yStart, mHasClip ? (int) Math.floor(mClipTop) : 0);
        yEnd = Math.min(yEnd, mHasClip ? (int) Math.ceil(mClipBottom) : mHeight);
        final float[] xs = new float[edges];
        final int[] ds = new int[edges];
        for (int y = yStart; y < yEnd; y++) {
            final float sample = y + 0.5f;
            int n = 0;
            for (int e = 0; e < edges; e++) {
                final float ya = Math.min(ey0[e], ey1[e]);
                final float yb = Math.max(ey0[e], ey1[e]);
                if (sample < ya || sample >= yb) continue;
                final float t = (sample - ey0[e]) / (ey1[e] - ey0[e]);
                final float x = ex0[e] + t * (ex1[e] - ex0[e]);
                // Insertion sort by x.
                int k = n++;
                while (k > 0 && xs[k - 1] > x) {
                    xs[k] = xs[k - 1];
                    ds[k] = ds[k - 1];
                    k--;
                }
                xs[k] = x;
                ds[k] = dir[e];
            }
            int winding = 0;
            for (int k = 0; k + 1 < n; k++) {
                winding = evenOdd ? (winding ^ 1) : winding + ds[k];
                if (winding != 0) {
                    fillDevice(Math.round(xs[k]), y, Math.round(xs[k + 1]), y + 1, color);
                }
            }
        }
    }

    public void drawPoint(float x, float y, Paint paint) {
        drawRect(x, y, x + 1f, y + 1f, paint);
    }

    public void drawPoints(float[] pts, int offset, int count, Paint paint) {
        for (int i = offset; i + 1 < offset + count; i += 2) drawPoint(pts[i], pts[i + 1], paint);
    }

    public void drawPoints(float[] pts, Paint paint) {
        drawPoints(pts, 0, pts.length, paint);
    }

    public void drawLine(float startX, float startY, float stopX, float stopY, Paint paint) {
        final int color = paintColor(paint);
        if (mBitmap != null && (startY == stopY || startX == stopX)) {
            // Axis-aligned lines fill the band they cover; one pixel wide starts at the line.
            if (!preparePaint(paint, color)) return;
            try {
                final float width = (paint != null) ? Math.max(1f, paint.getStrokeWidth()) : 1f;
                final float offset = (width - 1f) / 2f;
                float l, t, r, b;
                if (startY == stopY) {
                    l = Math.min(startX, stopX);
                    r = Math.max(startX, stopX);
                    t = startY - offset;
                    b = t + width;
                } else {
                    t = Math.min(startY, stopY);
                    b = Math.max(startY, stopY);
                    l = startX - offset;
                    r = l + width;
                }
                final float dl = l * mScaleX + mTranslateX, dr = r * mScaleX + mTranslateX;
                final float dt = t * mScaleY + mTranslateY, db = b * mScaleY + mTranslateY;
                fillDevice(Math.min(dl, dr), Math.min(dt, db), Math.max(dl, dr), Math.max(dt, db), color);
            } finally {
                clearPaint();
            }
            return;
        }
        if (!preparePaint(paint, color)) return;
        try {
            final float strokeWidth = (paint != null) ? Math.max(1f, paint.getStrokeWidth()) : 1f;
            if (mBitmap == null) {
                try {
                    native_drawLine(startX, startY, stopX, stopY, color, strokeWidth);
                } catch (Throwable ignored) {}
                return;
            }
            final Path line = new Path();
            line.moveTo(startX, startY);
            line.lineTo(stopX, stopY);
            strokeFlattened(line, strokeWidth, color);
        } finally {
            clearPaint();
        }
    }

    public void drawText(String text, float x, float y, Paint paint) {
        if (text == null || text.isEmpty() || mSuppressed) return;
        final int color = paintColor(paint);
        if ((color >>> 24) == 0) return;
        final float textSize = (paint != null) ? paint.getTextSize() : 16.0f;
        float ax = x;
        if (paint != null && paint.getTextAlign() != Paint.Align.LEFT) {
            final float w = paint.measureText(text);
            ax = paint.getTextAlign() == Paint.Align.CENTER ? x - w / 2f : x - w;
        }
        if (mBitmap != null) {
            final float dx = ax * mScaleX + mTranslateX;
            final float dy = y * mScaleY + mTranslateY;
            if (mHasClip && (dy < mClipTop || dy - textSize > mClipBottom || dx > mClipRight)) return;
            native_drawBitmapText(mBitmap.getPixels(), mWidth, mHeight, text, dx, dy, color, textSize,
                    paint != null ? paint.getShadowRadius() : 0,
                    paint != null ? paint.getShadowDx() : 0,
                    paint != null ? paint.getShadowDy() : 0,
                    paint != null ? paint.getShadowColor() : 0);
            return;
        }
        try {
            native_drawText(text, ax, y, color, textSize);
        } catch (Throwable t) {}
    }

    public void drawText(String text, int start, int end, float x, float y, Paint paint) {
        if (text != null) drawText(text.substring(start, end), x, y, paint);
    }

    public void drawText(CharSequence text, int start, int end, float x, float y, Paint paint) {
        if (text != null) drawText(text.subSequence(start, end).toString(), x, y, paint);
    }

    public void drawText(char[] text, int index, int count, float x, float y, Paint paint) {
        if (text != null) drawText(new String(text, index, count), x, y, paint);
    }

    public void drawBitmap(Bitmap bitmap, float left, float top, Paint paint) {
        if (bitmap == null || mSuppressed) return;
        if (mBitmap != null) {
            blitBitmap(bitmap, 0, 0, bitmap.getWidth(), bitmap.getHeight(), left, top,
                    bitmap.getWidth(), bitmap.getHeight(), paint);
            return;
        }
        int[] pixels = bitmap.getPixels();
        if (pixels != null) {
            ColorFilter filter = paint == null ? null : paint.getColorFilter();
            final int mode = blendMode(paint);
            try {
                if (mode != 3) native_setBlendMode(mode);
                native_drawBitmap(pixels, bitmap.getWidth(), bitmap.getHeight(), left, top,
                        Math.round((paint == null ? 255 : paint.getAlpha()) * mAlpha), filterColor(filter),
                        filterMode(filter), bitmap.isAlphaMask(), maskColor(paint));
            } finally {
                if (mode != 3) native_setBlendMode(3);
            }
        }
    }

    /** Colour drawn through an ALPHA_8 bitmap: the paint colour, opaque before the paint alpha. */
    private static int maskColor(Paint paint) {
        return paint == null ? 0xff000000 : (paint.getColor() | 0xff000000);
    }

    private void blitBitmap(Bitmap bitmap, int sx, int sy, int sw, int sh,
            float x, float y, float width, float height, Paint paint) {
        if (mSuppressed) return;
        ColorFilter filter = paint == null ? null : paint.getColorFilter();
        native_blitBitmap(mBitmap.getPixels(), mWidth, mHeight, bitmap.getPixels(),
                bitmap.getWidth(), bitmap.getHeight(), sx, sy, sw, sh,
                x * mScaleX + mTranslateX, y * mScaleY + mTranslateY, width * mScaleX, height * mScaleY,
                mHasClip ? bitmapClipEdge(mClipLeft, mWidth) : 0,
                mHasClip ? bitmapClipEdge(mClipTop, mHeight) : 0,
                mHasClip ? bitmapClipEdge(mClipRight, mWidth) : mWidth,
                mHasClip ? bitmapClipEdge(mClipBottom, mHeight) : mHeight,
                Math.round((paint == null ? 255 : paint.getAlpha()) * mAlpha), filterColor(filter), filterMode(filter),
                blendMode(paint), bitmap.isAlphaMask(), maskColor(paint));
    }

    private static int bitmapClipEdge(float edge, int limit) {
        return (int) Math.ceil(Math.max(0, Math.min(limit, edge)));
    }

    public void drawBitmap(Bitmap bitmap, Rect src, Rect dst, Paint paint) {
        if (bitmap == null || dst == null) return;
        drawBitmap(bitmap, src, new RectF(dst), paint);
    }

    public void drawBitmap(Bitmap bitmap, Rect src, RectF dst, Paint paint) {
        if (bitmap == null || dst == null) return;
        int bw = bitmap.getWidth();
        int bh = bitmap.getHeight();
        if (bw <= 0 || bh <= 0) return;
        int sx = (src != null) ? Math.max(0, src.left) : 0;
        int sy = (src != null) ? Math.max(0, src.top) : 0;
        int sw = (src != null) ? Math.min(bw - sx, src.width()) : bw;
        int sh = (src != null) ? Math.min(bh - sy, src.height()) : bh;
        if (sw <= 0 || sh <= 0 || mSuppressed) return;

        if (mBitmap == null) {
            int[] pixels = bitmap.getPixels();
            if (pixels != null) {
                final int mode = blendMode(paint);
                try {
                    ColorFilter filter = paint == null ? null : paint.getColorFilter();
                    if (mode != 3) native_setBlendMode(mode);
                    native_drawBitmapRegion(pixels, bw, bh, sx, sy, sw, sh, dst.left, dst.top, dst.width(), dst.height(),
                            Math.round((paint == null ? 255 : paint.getAlpha()) * mAlpha), filterColor(filter),
                            filterMode(filter), bitmap.isAlphaMask(), maskColor(paint));
                    return;
                } catch (Throwable t) {
                } finally {
                    if (mode != 3) native_setBlendMode(3);
                }
            }
        }

        if (mBitmap != null) blitBitmap(bitmap, sx, sy, sw, sh,
                dst.left, dst.top, dst.width(), dst.height(), paint);
    }

    public void drawBitmap(Bitmap bitmap, Matrix matrix, Paint paint) {
        if (bitmap == null) return;
        if (matrix == null || matrix.isIdentity()) {
            drawBitmap(bitmap, 0f, 0f, paint);
            return;
        }
        final int count = save();
        try {
            concat(matrix);
            drawBitmap(bitmap, 0f, 0f, paint);
        } finally {
            restoreToCount(count);
        }
    }

    public void drawRenderNode(RenderNode renderNode) {
        if (renderNode != null) {
            renderNode.drawOn(this);
        }
    }

    public void drawPicture(Picture picture) {
        if (picture != null) {
            picture.draw(this);
        }
    }

    public void flush() {
        if (mBitmap != null || mLayerCount > 0) return;
        try {
            native_flush();
        } catch (Throwable t) {}
    }

    public Bitmap getBitmap() {
        return mBitmap;
    }
}
