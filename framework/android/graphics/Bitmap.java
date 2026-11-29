package android.graphics;

/** Represents a bitmap image. */





public final class Bitmap {
    /** bitmap configuration: argb_8888. */
    public static final int ARGB_8888 = 0;
    /** bitmap configuration: rgb_565. */
    public static final int RGB_565 = 1;
    /** bitmap configuration: alpha_8. */
    public static final int ALPHA_8 = 2;

    private final int mWidth;
    private final int mHeight;
    private final int mConfig;
    private Config mApiConfig;
    private boolean mHasAlpha = true;
    private ColorSpace mColorSpace = ColorSpace.get(ColorSpace.Named.SRGB);
    private int mDensity = 160;
    private int[] mPixels;

    // Bulk pixel work runs natively: a per-pixel Java loop costs hundreds of interpreted
    // instructions per pixel, which makes a text-sized bitmap take hundreds of milliseconds.
    private static native void nativeCopyPixels(int[] src, int config, byte[] dst, int dstOffset);
    private static native void nativeReadPixels(int[] dst, int config, byte[] src, int srcOffset);
    private static native void nativeFill(int[] pixels, int color);
    private static native void nativeFillRect(int[] pixels, int stride, int left, int top, int right,
                                              int bottom, int color, int mode);
    private static native void nativeShadeRect(int[] pixels, int stride, int left, int top, int right,
                                               int bottom, int mode, int kind, float[] params, int[] colors,
                                               float[] stops, int[] texels, int texWidth, int texHeight,
                                               int tiles, int alpha, int filterColor, int filterMode);

    /** Shared staging buffer for copies without accessible byte arrays. */
    private static byte[] sCopyScratch = new byte[0];

    private int configCode() {
        return mApiConfig == Config.ALPHA_8 ? 1 :
               mApiConfig == Config.RGB_565 ? 2 :
               mApiConfig == Config.ARGB_4444 ? 3 : 0;
    }

    private Bitmap(int width, int height, int config) {
        if (width <= 0 || height <= 0 || (long) width * height > Integer.MAX_VALUE / 4) {
            throw new IllegalArgumentException("Invalid bitmap dimensions");
        }
        mWidth = width;
        mHeight = height;
        mConfig = config;
        mApiConfig = config == RGB_565 ? Config.RGB_565 :
                     config == ALPHA_8 ? Config.ALPHA_8 : Config.ARGB_8888;
        mHasAlpha = config != RGB_565;
        mPixels = new int[width * height];
    }

    private Bitmap(int width, int height, Config config) {
        this(width, height, config == Config.RGB_565 ? RGB_565 :
                            config == Config.ALPHA_8 ? ALPHA_8 : ARGB_8888);
        if (config != null) mApiConfig = config;
    }

    /**
     * create a bitmap.
     */
    public static Bitmap createBitmap(int width, int height, int config) {
        return new Bitmap(width, height, config);
    }

    /**
     * create a bitmap with a Config rather than an int.
     *
     * This is the signature apps actually reference —
     * {@code createBitmap(IILandroid/graphics/Bitmap$Config;)Landroid/graphics/Bitmap;} —
     * and all five real APKs in the corpus need it. The int form below is the internal one;
     * having only that left every ordinary createBitmap call unresolved.
     */
    public static Bitmap createBitmap(int width, int height, Config config) {
        return new Bitmap(width, height, config);
    }

    public static Bitmap createBitmap(int width, int height, Config config, boolean hasAlpha) {
        return createBitmap(null, width, height, config, hasAlpha, ColorSpace.get(ColorSpace.Named.SRGB));
    }

    public static Bitmap createBitmap(int width, int height, Config config,
                                      boolean hasAlpha, ColorSpace colorSpace) {
        return createBitmap(null, width, height, config, hasAlpha, colorSpace);
    }

    public static Bitmap createBitmap(android.util.DisplayMetrics display,
                                      int width, int height, Config config) {
        return createBitmap(display, width, height, config, config != Config.RGB_565,
                ColorSpace.get(ColorSpace.Named.SRGB));
    }

    public static Bitmap createBitmap(android.util.DisplayMetrics display,
                                      int width, int height, Config config, boolean hasAlpha) {
        return createBitmap(display, width, height, config, hasAlpha, ColorSpace.get(ColorSpace.Named.SRGB));
    }

    public static Bitmap createBitmap(android.util.DisplayMetrics display,
                                      int width, int height, Config config,
                                      boolean hasAlpha, ColorSpace colorSpace) {
        Bitmap bm = new Bitmap(width, height, config);
        bm.mHasAlpha = config != Config.RGB_565 && hasAlpha;
        bm.mColorSpace = colorSpace != null ? colorSpace : ColorSpace.get(ColorSpace.Named.SRGB);
        if (display != null && display.densityDpi > 0) {
            bm.mDensity = display.densityDpi;
        }
        return bm;
    }

    public static Bitmap createBitmap(Bitmap source) {
        if (source == null) return null;
        Bitmap copy = new Bitmap(source.mWidth, source.mHeight, source.mApiConfig);
        System.arraycopy(source.mPixels, 0, copy.mPixels, 0, source.mPixels.length);
        return copy;
    }

    public static Bitmap createBitmap(int[] colors, int width, int height, Config config) {
        Bitmap bitmap = new Bitmap(width, height, config);
        if (colors != null) System.arraycopy(colors, 0, bitmap.mPixels, 0,
                                            Math.min(colors.length, bitmap.mPixels.length));
        return bitmap;
    }

    /**
     * Scale `src` to the given size.
     *
     * Nearest-neighbour, chosen deliberately over bilinear: the callers in the corpus scale
     * icons and thumbnails where a visibly blocky result is obvious, while a smoothing
     * filter that is subtly wrong is not. `filter` is accepted and ignored, which is the
     * honest reading of "no filtering implemented".
     */
    public static Bitmap createScaledBitmap(Bitmap src, int dstWidth, int dstHeight,
                                            boolean filter) {
        if (src == null || dstWidth <= 0 || dstHeight <= 0) return null;
        Bitmap out = new Bitmap(dstWidth, dstHeight, src.mApiConfig);
        if (src.mWidth == 0 || src.mHeight == 0) return out;
        for (int y = 0; y < dstHeight; ++y) {
            final int srcY = (int) ((long) y * src.mHeight / dstHeight);
            for (int x = 0; x < dstWidth; ++x) {
                final int srcX = (int) ((long) x * src.mWidth / dstWidth);
                out.mPixels[y * dstWidth + x] = src.mPixels[srcY * src.mWidth + srcX];
            }
        }
        return out;
    }

    /**
     * create a bitmap from an array of pixels.
     */
    public static Bitmap createBitmap(int[] colors, int width, int height, int config) {
        Bitmap b = new Bitmap(width, height, config);
        if (colors != null) {
            System.arraycopy(colors, 0, b.mPixels, 0, Math.min(colors.length, b.mPixels.length));
        }
        return b;
    }

    /**
     * returns bitmap width.
     */
    public int getWidth() {
        return mWidth;
    }

    /**
     * returns bitmap height.
     */
    public int getHeight() {
        return mHeight;
    }

    /** The int config this Bitmap was created with. */







    public int getConfigInt() {
        return mConfig;
    }

    /**
     * returns pixels at (x, y).
     */
    public int getPixel(int x, int y) {
        if (x < 0 || y < 0 || x >= mWidth || y >= mHeight) return 0;
        return mPixels[y * mWidth + x];
    }

    /**
     * set pixels at (x, y).
     */
    public void setPixel(int x, int y, int color) {
        if (x < 0 || y < 0 || x >= mWidth || y >= mHeight) return;
        mPixels[y * mWidth + x] = color;
    }

    /**
     * copies the pixels into an array.
     */
    public void getPixels(int[] pixels, int offset, int stride, int x, int y,
                          int width, int height) {
        final int c0 = Math.max(x, 0);
        final int c1 = Math.min(x + width, mWidth);
        if (c1 <= c0) return;
        for (int row = 0; row < height; row++) {
            final int srcY = y + row;
            if (srcY < 0 || srcY >= mHeight) continue;
            System.arraycopy(mPixels, srcY * mWidth + c0, pixels,
                    offset + row * stride + (c0 - x), c1 - c0);
        }
    }

    /**
     * set pixels from an array.
     */
    public void setPixels(int[] pixels, int offset, int stride, int x, int y,
                          int width, int height) {
        final int c0 = Math.max(x, 0);
        final int c1 = Math.min(x + width, mWidth);
        if (c1 <= c0) return;
        for (int row = 0; row < height; row++) {
            final int dstY = y + row;
            if (dstY < 0 || dstY >= mHeight) continue;
            System.arraycopy(pixels, offset + row * stride + (c0 - x), mPixels,
                    dstY * mWidth + c0, c1 - c0);
        }
    }

    /**
     * bitmap recycling.
     */
    public void recycle() {
        mPixels = null;
    }

    /**
     * returns whether the bitmap has been recycled or not.
     */
    public boolean isRecycled() {
        return mPixels == null;
    }

    public int[] getPixels() {
        return mPixels;
    }

    public int getRowBytes() {
        return mWidth * (mApiConfig == Config.ALPHA_8 ? 1 :
                        mApiConfig == Config.RGB_565 || mApiConfig == Config.ARGB_4444 ? 2 : 4);
    }

    public int getByteCount() { return getRowBytes() * mHeight; }

    /** Fills the part of the rectangle that lies inside the bitmap. */
    void fillRect(int left, int top, int right, int bottom, int color) {
        fillRect(left, top, right, bottom, color, -1);
    }

    /** Fills with a Porter-Duff mode; -1 is source-over. */
    void fillRect(int left, int top, int right, int bottom, int color, int mode) {
        if (mPixels == null) throw new IllegalStateException("Bitmap is recycled");
        left = Math.max(0, left);
        top = Math.max(0, top);
        right = Math.min(mWidth, right);
        bottom = Math.min(mHeight, bottom);
        if (left >= right || top >= bottom) return;
        nativeFillRect(mPixels, mWidth, left, top, right, bottom, color, mode);
    }

    /** Fills with shader colours; |params| holds the geometry and the pixel-to-shader transform. */
    void shadeRect(int left, int top, int right, int bottom, int mode, int kind, float[] params,
                   int[] colors, float[] stops, Bitmap texture, int tiles, int alpha,
                   int filterColor, int filterMode) {
        if (mPixels == null) throw new IllegalStateException("Bitmap is recycled");
        left = Math.max(0, left);
        top = Math.max(0, top);
        right = Math.min(mWidth, right);
        bottom = Math.min(mHeight, bottom);
        if (left >= right || top >= bottom) return;
        final int[] texels = texture != null ? texture.mPixels : null;
        nativeShadeRect(mPixels, mWidth, left, top, right, bottom, mode, kind, params, colors, stops,
                texels, texture != null ? texture.mWidth : 0, texture != null ? texture.mHeight : 0,
                tiles, alpha, filterColor, filterMode);
    }

    /** An ALPHA_8 bitmap is drawn as coverage of the paint colour. */
    boolean isAlphaMask() {
        return mApiConfig == Config.ALPHA_8;
    }

    public void eraseColor(int color) {
        if (mPixels == null) throw new IllegalStateException("Bitmap is recycled");
        nativeFill(mPixels, color);
    }

    public void copyPixelsFromBuffer(java.nio.Buffer source) {
        if (mPixels == null) throw new IllegalStateException("Bitmap is recycled");
        if (source == null) throw new NullPointerException("source");
        final int shift;
        if (source instanceof java.nio.ByteBuffer) shift = 0;
        else if (source instanceof java.nio.ShortBuffer) shift = 1;
        else if (source instanceof java.nio.IntBuffer) shift = 2;
        else throw new RuntimeException("Unsupported buffer type");
        final int count = getByteCount();
        if (((long) source.remaining() << shift) < count) {
            throw new RuntimeException("Buffer is too small");
        }
        if (mApiConfig == Config.RGBA_F16 || mApiConfig == Config.HARDWARE) {
            throw new IllegalStateException("Unsupported bitmap configuration");
        }
        final int position = source.position();
        if (shift == 0 && ((java.nio.ByteBuffer) source).hasArray()) {
            java.nio.ByteBuffer bytes = (java.nio.ByteBuffer) source;
            nativeReadPixels(mPixels, configCode(), bytes.array(), bytes.arrayOffset() + position);
        } else {
            synchronized (Bitmap.class) {
                if (sCopyScratch.length < count) sCopyScratch = new byte[count];
                if (shift == 0) {
                    try { ((java.nio.ByteBuffer) source).get(sCopyScratch, 0, count); }
                    finally { source.position(position); }
                } else {
                    final int mask = (1 << shift) - 1;
                    int packed = 0;
                    for (int i = 0; i < count; i++) {
                        if ((i & mask) == 0) {
                            int index = position + (i >> shift);
                            packed = shift == 1 ? ((java.nio.ShortBuffer) source).get(index) & 65535 :
                                                  ((java.nio.IntBuffer) source).get(index);
                        }
                        sCopyScratch[i] = (byte) (packed >>> ((i & mask) * 8));
                    }
                }
                nativeReadPixels(mPixels, configCode(), sCopyScratch, 0);
            }
        }
        source.position(position + (count >> shift));
    }

    public void copyPixelsToBuffer(java.nio.Buffer destination) {
        if (mPixels == null) throw new IllegalStateException("Bitmap is recycled");
        final int shift;
        if (destination instanceof java.nio.ByteBuffer) shift = 0;
        else if (destination instanceof java.nio.ShortBuffer) shift = 1;
        else if (destination instanceof java.nio.IntBuffer) shift = 2;
        else throw new RuntimeException("Unsupported buffer type");
        if (((long) destination.remaining() << shift) < getByteCount()) {
            throw new RuntimeException("Buffer is too small");
        }
        if (mApiConfig == Config.RGBA_F16 || mApiConfig == Config.HARDWARE) {
            throw new IllegalStateException("Unsupported bitmap configuration");
        }
        if (destination instanceof java.nio.ByteBuffer) {
            final java.nio.ByteBuffer bytes = (java.nio.ByteBuffer) destination;
            final int count = getByteCount();
            if (bytes.hasArray()) {
                nativeCopyPixels(mPixels, configCode(), bytes.array(),
                        bytes.arrayOffset() + bytes.position());
                bytes.position(bytes.position() + count);
            } else {
                synchronized (Bitmap.class) {
                    if (sCopyScratch.length < count) sCopyScratch = new byte[count];
                    nativeCopyPixels(mPixels, configCode(), sCopyScratch, 0);
                    bytes.put(sCopyScratch, 0, count);
                }
            }
            return;
        }
        final int stride = getRowBytes() / mWidth;
        int packed = 0, used = 0;
        for (int pixel : mPixels) {
            int a = pixel >>> 24;
            int r = (((pixel >>> 16) & 255) * a + 127) / 255;
            int g = (((pixel >>> 8) & 255) * a + 127) / 255;
            int b = ((pixel & 255) * a + 127) / 255;
            int value = r | (g << 8) | (b << 16) | (a << 24);
            if (mApiConfig == Config.ALPHA_8) value = a;
            else if (mApiConfig == Config.RGB_565) {
                value = (((pixel >>> 19) & 31) << 11) |
                        (((pixel >>> 10) & 63) << 5) | ((pixel >>> 3) & 31);
            } else if (mApiConfig == Config.ARGB_4444) {
                value = ((a >> 4) << 12) | ((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4);
            }
            for (int i = 0; i < stride; ++i) {
                int next = (value >>> (i * 8)) & 255;
                if (shift == 0) ((java.nio.ByteBuffer) destination).put((byte) next);
                else {
                    packed |= next << (used * 8);
                    if (++used == (1 << shift)) {
                        if (shift == 1) ((java.nio.ShortBuffer) destination).put((short) packed);
                        else ((java.nio.IntBuffer) destination).put(packed);
                        packed = used = 0;
                    }
                }
            }
        }
        if (used != 0) {
            final int mask = -1 >>> (32 - used * 8);
            final int position = destination.position();
            if (shift == 1) {
                java.nio.ShortBuffer shorts = (java.nio.ShortBuffer) destination;
                shorts.put(position, (short) (packed | (shorts.get(position) & ~mask)));
            } else {
                java.nio.IntBuffer ints = (java.nio.IntBuffer) destination;
                ints.put(position, packed | (ints.get(position) & ~mask));
            }
        }
    }

    /** Pixel format enum matching AOSP Bitmap.Config. */
    public enum Config {
        ALPHA_8(1),
        RGB_565(3),
        ARGB_4444(4),
        ARGB_8888(5),
        RGBA_F16(6),
        HARDWARE(7);

        final int nativeInt;

        Config(int ni) {
            this.nativeInt = ni;
        }

        public int nativeInt() {
            return nativeInt;
        }
    }

    /** Format for compress() matching AOSP Bitmap.CompressFormat. */
    public enum CompressFormat {
        JPEG(0),
        PNG(1),
        WEBP(2),
        WEBP_LOSSY(3),
        WEBP_LOSSLESS(4);

        final int nativeInt;

        CompressFormat(int ni) {
            this.nativeInt = ni;
        }

        public int nativeInt() {
            return nativeInt;
        }
    }

    /** Android's getConfig, returning the Config instance. */





    public Config getConfig() {
        return mApiConfig;
    }

    public boolean hasAlpha() {
        return mHasAlpha && mApiConfig != Config.RGB_565;
    }

    public void setHasAlpha(boolean hasAlpha) {
        mHasAlpha = mApiConfig != Config.RGB_565 && hasAlpha;
    }

    public ColorSpace getColorSpace() {
        return mColorSpace;
    }

    public void setColorSpace(ColorSpace colorSpace) {
        if (colorSpace != null) mColorSpace = colorSpace;
    }

    public int getDensity() {
        return mDensity;
    }

    public void setDensity(int density) {
        mDensity = density;
    }

    public void prepareToDraw() {
    }

    /** Bytes backing the pixels: every config is stored as 32-bit pixels here. */
    public int getAllocationByteCount() {
        if (mPixels == null) return 0;
        return mPixels.length * 4;
    }

    public boolean isMutable() {
        return true;
    }

    public boolean isPremultiplied() {
        return false;
    }

    /** Copies the pixels into a new bitmap of |config|; HARDWARE and F16 store as 8888 here. */
    public Bitmap copy(Config config, boolean isMutable) {
        if (mPixels == null) throw new IllegalStateException("Can't copy a recycled bitmap");
        if (config == null) throw new NullPointerException("config");
        Bitmap copy = new Bitmap(mWidth, mHeight, config);
        if (config == Config.ALPHA_8) {
            for (int i = 0; i < mPixels.length; i++) copy.mPixels[i] = mPixels[i] & 0xff000000;
        } else if (config == Config.RGB_565) {
            for (int i = 0; i < mPixels.length; i++) copy.mPixels[i] = mPixels[i] | 0xff000000;
        } else {
            System.arraycopy(mPixels, 0, copy.mPixels, 0, mPixels.length);
        }
        copy.mDensity = mDensity;
        copy.mColorSpace = mColorSpace;
        copy.mHasAlpha = config != Config.RGB_565 && mHasAlpha;
        return copy;
    }

    /** Report unsupported bitmap encoding. */





    public boolean compress(CompressFormat format, int quality, java.io.OutputStream stream) {
        return false;
    }

}
