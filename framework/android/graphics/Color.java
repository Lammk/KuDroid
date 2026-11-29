package android.graphics;

import java.util.Locale;

/** Provides ARGB int and 64-bit ColorLong constants and conversion helpers. */
public class Color {
    public static final int BLACK = 0xFF000000;
    public static final int WHITE = 0xFFFFFFFF;
    public static final int RED = 0xFFFF0000;
    public static final int GREEN = 0xFF00FF00;
    public static final int BLUE = 0xFF0000FF;
    public static final int YELLOW = 0xFFFFFF00;
    public static final int CYAN = 0xFF00FFFF;
    public static final int MAGENTA = 0xFFFF00FF;
    public static final int GRAY = 0xFF808080;
    public static final int LTGRAY = 0xFFC0C0C0;
    public static final int DKGRAY = 0xFF404040;
    public static final int TRANSPARENT = 0x00000000;

    private final float[] mComponents;
    private final ColorSpace mColorSpace;

    private Color(float[] components, ColorSpace colorSpace) {
        mComponents = components;
        mColorSpace = colorSpace;
    }

    public static int alpha(int color) {
        return color >>> 24;
    }

    public static int red(int color) {
        return (color >> 16) & 0xFF;
    }

    public static int green(int color) {
        return (color >> 8) & 0xFF;
    }

    public static int blue(int color) {
        return color & 0xFF;
    }

    public static int argb(int alpha, int red, int green, int blue) {
        return ((alpha & 0xFF) << 24) | ((red & 0xFF) << 16) | ((green & 0xFF) << 8) | (blue & 0xFF);
    }

    public static int argb(float alpha, float red, float green, float blue) {
        return (clampByte(alpha) << 24) | (clampByte(red) << 16) | (clampByte(green) << 8) | clampByte(blue);
    }

    public static int rgb(int red, int green, int blue) {
        return 0xFF000000 | ((red & 0xFF) << 16) | ((green & 0xFF) << 8) | (blue & 0xFF);
    }

    public static int rgb(float red, float green, float blue) {
        return 0xFF000000 | (clampByte(red) << 16) | (clampByte(green) << 8) | clampByte(blue);
    }

    public static long pack(int color) {
        return (color & 0xFFFFFFFFL) << 32;
    }

    public static long pack(float red, float green, float blue) {
        return pack(red, green, blue, 1.0f, ColorSpace.get(ColorSpace.Named.SRGB));
    }

    public static long pack(float red, float green, float blue, float alpha) {
        return pack(red, green, blue, alpha, ColorSpace.get(ColorSpace.Named.SRGB));
    }

    public static long pack(float red, float green, float blue, float alpha, ColorSpace colorSpace) {
        if (colorSpace == null || colorSpace.isSrgb()) {
            return pack(argb(alpha, red, green, blue));
        }
        int id = colorSpace.getId() & 0x3F;
        long r = floatToHalf(red) & 0xFFFFL;
        long g = floatToHalf(green) & 0xFFFFL;
        long b = floatToHalf(blue) & 0xFFFFL;
        long a = Math.max(0, Math.min(1023, Math.round(alpha * 1023.0f))) & 0x3FFL;
        return (r << 48) | (g << 32) | (b << 16) | (a << 6) | (id & 0x3FL);
    }

    public static boolean isSrgb(long color) {
        return (color & 0x3FL) == 0L;
    }

    public static ColorSpace colorSpace(long color) {
        return ColorSpace.get((int) (color & 0x3FL));
    }

    public static float red(long color) {
        if ((color & 0x3FL) == 0L) return ((color >>> 48) & 0xFFL) / 255.0f;
        return halfToFloat((short) ((color >>> 48) & 0xFFFFL));
    }

    public static float green(long color) {
        if ((color & 0x3FL) == 0L) return ((color >>> 40) & 0xFFL) / 255.0f;
        return halfToFloat((short) ((color >>> 32) & 0xFFFFL));
    }

    public static float blue(long color) {
        if ((color & 0x3FL) == 0L) return ((color >>> 32) & 0xFFL) / 255.0f;
        return halfToFloat((short) ((color >>> 16) & 0xFFFFL));
    }

    public static float alpha(long color) {
        if ((color & 0x3FL) == 0L) return ((color >>> 56) & 0xFFL) / 255.0f;
        return ((color >>> 6) & 0x3FFL) / 1023.0f;
    }

    public static int toArgb(long color) {
        int id = (int) (color & 0x3FL);
        if (id == 0) {
            return (int) (color >>> 32);
        }
        float r = halfToFloat((short) ((color >>> 48) & 0xFFFFL));
        float g = halfToFloat((short) ((color >>> 32) & 0xFFFFL));
        float b = halfToFloat((short) ((color >>> 16) & 0xFFFFL));
        float a = ((color >>> 6) & 0x3FFL) / 1023.0f;
        if (id == ColorSpace.Named.LINEAR_SRGB.ordinal()
                || id == ColorSpace.Named.LINEAR_EXTENDED_SRGB.ordinal()) {
            r = linearToSrgb(r);
            g = linearToSrgb(g);
            b = linearToSrgb(b);
        }
        return argb(a, r, g, b);
    }

    public static Color valueOf(int color) {
        return new Color(
                new float[] { red(color) / 255.0f, green(color) / 255.0f, blue(color) / 255.0f, alpha(color) / 255.0f },
                ColorSpace.get(ColorSpace.Named.SRGB));
    }

    public static Color valueOf(long color) {
        return new Color(
                new float[] { red(color), green(color), blue(color), alpha(color) },
                colorSpace(color));
    }

    public ColorSpace getColorSpace() { return mColorSpace; }
    public float red() { return mComponents[0]; }
    public float green() { return mComponents[1]; }
    public float blue() { return mComponents[2]; }
    public float alpha() { return mComponents[3]; }
    public int toArgb() { return argb(mComponents[3], mComponents[0], mComponents[1], mComponents[2]); }
    public long pack() { return pack(mComponents[0], mComponents[1], mComponents[2], mComponents[3], mColorSpace); }

    public static float luminance(int color) {
        double r = srgbToLinear(red(color) / 255.0f);
        double g = srgbToLinear(green(color) / 255.0f);
        double b = srgbToLinear(blue(color) / 255.0f);
        return (float) (0.2126 * r + 0.7152 * g + 0.0722 * b);
    }

    public static void colorToHSV(int color, float[] hsv) {
        RGBToHSV(red(color), green(color), blue(color), hsv);
    }

    public static void RGBToHSV(int red, int green, int blue, float[] hsv) {
        if (hsv == null || hsv.length < 3) throw new RuntimeException("3 components required for hsv");
        float rf = red / 255.0f;
        float gf = green / 255.0f;
        float bf = blue / 255.0f;
        float max = Math.max(rf, Math.max(gf, bf));
        float min = Math.min(rf, Math.min(gf, bf));
        float delta = max - min;
        float h = 0.0f;
        if (delta != 0.0f) {
            if (max == rf) h = 60.0f * (((gf - bf) / delta) % 6.0f);
            else if (max == gf) h = 60.0f * (((bf - rf) / delta) + 2.0f);
            else h = 60.0f * (((rf - gf) / delta) + 4.0f);
            if (h < 0.0f) h += 360.0f;
        }
        hsv[0] = h;
        hsv[1] = max == 0.0f ? 0.0f : (delta / max);
        hsv[2] = max;
    }

    public static int HSVToColor(float[] hsv) {
        return HSVToColor(0xFF, hsv);
    }

    public static int HSVToColor(int alpha, float[] hsv) {
        if (hsv == null || hsv.length < 3) throw new RuntimeException("3 components required for hsv");
        float h = ((hsv[0] % 360.0f) + 360.0f) % 360.0f;
        float s = Math.max(0.0f, Math.min(1.0f, hsv[1]));
        float v = Math.max(0.0f, Math.min(1.0f, hsv[2]));
        float c = v * s;
        float x = c * (1.0f - Math.abs(((h / 60.0f) % 2.0f) - 1.0f));
        float m = v - c;
        float rf, gf, bf;
        if (h < 60.0f) { rf = c; gf = x; bf = 0f; }
        else if (h < 120.0f) { rf = x; gf = c; bf = 0f; }
        else if (h < 180.0f) { rf = 0f; gf = c; bf = x; }
        else if (h < 240.0f) { rf = 0f; gf = x; bf = c; }
        else if (h < 300.0f) { rf = x; gf = 0f; bf = c; }
        else { rf = c; gf = 0f; bf = x; }
        return argb(alpha, clampByte(rf + m), clampByte(gf + m), clampByte(bf + m));
    }

    public static int parseColor(String colorString) {
        if (colorString == null) throw new IllegalArgumentException("Unknown color");
        String s = colorString.trim();
        if (s.startsWith("#")) {
            long color = Long.parseLong(s.substring(1), 16);
            if (s.length() == 7) {
                color |= 0x00000000FF000000L;
            } else if (s.length() != 9) {
                throw new IllegalArgumentException("Unknown color: " + colorString);
            }
            return (int) color;
        }
        String lower = s.toLowerCase(Locale.ROOT);
        if ("black".equals(lower)) return BLACK;
        if ("darkgray".equals(lower) || "darkgrey".equals(lower)) return DKGRAY;
        if ("gray".equals(lower) || "grey".equals(lower)) return GRAY;
        if ("lightgray".equals(lower) || "lightgrey".equals(lower)) return LTGRAY;
        if ("white".equals(lower)) return WHITE;
        if ("red".equals(lower)) return RED;
        if ("green".equals(lower)) return GREEN;
        if ("blue".equals(lower)) return BLUE;
        if ("yellow".equals(lower)) return YELLOW;
        if ("cyan".equals(lower) || "aqua".equals(lower)) return CYAN;
        if ("magenta".equals(lower) || "fuchsia".equals(lower)) return MAGENTA;
        if ("transparent".equals(lower)) return TRANSPARENT;
        throw new IllegalArgumentException("Unknown color: " + colorString);
    }

    private static int clampByte(float v) {
        if (v <= 0.0f || Float.isNaN(v)) return 0;
        if (v >= 1.0f) return 255;
        return Math.round(v * 255.0f);
    }

    private static float linearToSrgb(float c) {
        if (c <= 0.0f || Float.isNaN(c)) return 0.0f;
        if (c >= 1.0f) return 1.0f;
        return c <= 0.0031308f ? c * 12.92f : (float) (1.055 * Math.pow(c, 1.0 / 2.4) - 0.055);
    }

    private static double srgbToLinear(float c) {
        return c <= 0.04045f ? c / 12.92 : Math.pow((c + 0.055) / 1.055, 2.4);
    }

    private static float halfToFloat(short h) {
        int bits = h & 0xFFFF;
        int sign = (bits >>> 15) & 0x1;
        int exp = (bits >>> 10) & 0x1F;
        int mant = bits & 0x3FF;
        if (exp == 0) {
            if (mant == 0) return sign != 0 ? -0.0f : 0.0f;
            float val = mant * (1.0f / 16777216.0f);
            return sign != 0 ? -val : val;
        }
        if (exp == 31) {
            if (mant == 0) return sign != 0 ? Float.NEGATIVE_INFINITY : Float.POSITIVE_INFINITY;
            return Float.NaN;
        }
        int fBits = (sign << 31) | ((exp + 112) << 23) | (mant << 13);
        return Float.intBitsToFloat(fBits);
    }

    private static short floatToHalf(float f) {
        int bits = Float.floatToRawIntBits(f);
        int sign = (bits >>> 16) & 0x8000;
        int exp = ((bits >>> 23) & 0xFF) - 112;
        int mant = bits & 0x7FFFFF;
        if (exp <= 0) {
            if (exp < -10) return (short) sign;
            mant |= 0x800000;
            int shift = 14 - exp;
            return (short) (sign | (mant >>> shift));
        }
        if (exp >= 31) {
            return (short) (sign | 0x7C00 | (mant != 0 ? 0x0200 : 0));
        }
        return (short) (sign | (exp << 10) | (mant >>> 13));
    }
}
