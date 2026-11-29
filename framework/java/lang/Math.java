package java.lang;

public final class Math {

    public static final double E = 2.718281828459045;
    public static final double PI = 3.141592653589793;

    private Math() {
    }

    public static int abs(int a) {
        return a < 0 ? -a : a;
    }

    public static long abs(long a) {
        return a < 0 ? -a : a;
    }

    public static float abs(float a) {
        return a < 0 ? -a : a;
    }

    public static double abs(double a) {
        return a < 0 ? -a : a;
    }

    public static int max(int a, int b) {
        return a > b ? a : b;
    }

    public static long max(long a, long b) {
        return a > b ? a : b;
    }

    public static float max(float a, float b) {
        return a > b ? a : b;
    }

    public static double max(double a, double b) {
        return a > b ? a : b;
    }

    public static int min(int a, int b) {
        return a < b ? a : b;
    }

    public static long min(long a, long b) {
        return a < b ? a : b;
    }

    public static float min(float a, float b) {
        return a < b ? a : b;
    }

    public static double min(double a, double b) {
        return a < b ? a : b;
    }

    public static int signum(int a) {
        return a > 0 ? 1 : (a < 0 ? -1 : 0);
    }

    public static double signum(double a) {
        return a > 0 ? 1.0 : (a < 0 ? -1.0 : a);
    }

    /** Zero and NaN are returned unchanged, keeping the sign of zero. */
    public static float signum(float a) {
        return a > 0 ? 1.0f : (a < 0 ? -1.0f : a);
    }

    /** Unbiased binary exponent; MAX_EXPONENT + 1 for NaN or infinity, MIN_EXPONENT - 1 for zero or subnormal. */
    public static int getExponent(double d) {
        return (int) (((Double.doubleToRawLongBits(d) & 0x7FF0000000000000L) >> 52) - 1023);
    }

    public static int getExponent(float f) {
        return ((Float.floatToRawIntBits(f) & 0x7F800000) >> 23) - 127;
    }

    /** Distance from |d| to the next larger double in magnitude. */
    public static double ulp(double d) {
        final int exp = getExponent(d);
        if (exp == 1024) return Math.abs(d);
        if (exp == -1023) return Double.MIN_VALUE;
        if (exp >= -1022 + 52) return Double.longBitsToDouble(((long) (exp - 52 + 1023)) << 52);
        // The ulp of a small normal value is subnormal.
        return Double.longBitsToDouble(1L << (exp + 1022));
    }

    public static float ulp(float f) {
        final int exp = getExponent(f);
        if (exp == 128) return Math.abs(f);
        if (exp == -127) return Float.MIN_VALUE;
        if (exp >= -126 + 23) return Float.intBitsToFloat((exp - 23 + 127) << 23);
        return Float.intBitsToFloat(1 << (exp + 126));
    }

    public static double nextUp(double d) {
        if (Double.isNaN(d) || d == Double.POSITIVE_INFINITY) return d;
        if (d == 0.0) return Double.MIN_VALUE;
        final long bits = Double.doubleToRawLongBits(d);
        return Double.longBitsToDouble(bits + (d > 0 ? 1 : -1));
    }

    public static double nextDown(double d) {
        if (Double.isNaN(d) || d == Double.NEGATIVE_INFINITY) return d;
        if (d == 0.0) return -Double.MIN_VALUE;
        final long bits = Double.doubleToRawLongBits(d);
        return Double.longBitsToDouble(bits + (d > 0 ? -1 : 1));
    }

    public static int round(float a) {
        return (int) floor(a + 0.5f);
    }

    public static long round(double a) {
        return (long) floor(a + 0.5d);
    }

    public static int floorDiv(int a, int b) {
        int q = a / b;
        if ((a ^ b) < 0 && q * b != a) {
            q--;
        }
        return q;
    }

    public static int floorMod(int a, int b) {
        return a - floorDiv(a, b) * b;
    }

    public static long floorDiv(long a, long b) {
        long q = a / b;
        if ((a ^ b) < 0 && q * b != a) {
            q--;
        }
        return q;
    }

    public static long floorMod(long a, long b) {
        return a - floorDiv(a, b) * b;
    }

    public static int addExact(int a, int b) {
        int r = a + b;
        if (((a ^ r) & (b ^ r)) < 0) {
            throw new ArithmeticException("integer overflow");
        }
        return r;
    }

    public static long addExact(long a, long b) {
        long r = a + b;
        if (((a ^ r) & (b ^ r)) < 0) {
            throw new ArithmeticException("long overflow");
        }
        return r;
    }

    public static int subtractExact(int a, int b) {
        int r = a - b;
        if (((a ^ b) & (a ^ r)) < 0) {
            throw new ArithmeticException("integer overflow");
        }
        return r;
    }

    public static long subtractExact(long a, long b) {
        long r = a - b;
        if (((a ^ b) & (a ^ r)) < 0) {
            throw new ArithmeticException("long overflow");
        }
        return r;
    }

    public static int multiplyExact(int a, int b) {
        long r = (long) a * (long) b;
        if ((int) r != r) {
            throw new ArithmeticException("integer overflow");
        }
        return (int) r;
    }

    public static long multiplyExact(long a, long b) {
        long r = a * b;
        long ax = abs(a);
        long ay = abs(b);
        if (((ax | ay) >>> 31 != 0)) {
            if (((b != 0) && (r / b != a)) || (a == Long.MIN_VALUE && b == -1L)) {
                throw new ArithmeticException("long overflow");
            }
        }
        return r;
    }

    public static int toIntExact(long value) {
        if ((int) value != value) {
            throw new ArithmeticException("integer overflow");
        }
        return (int) value;
    }

    public static double toRadians(double angdeg) {
        return angdeg / 180.0 * PI;
    }

    public static double toDegrees(double angrad) {
        return angrad * 180.0 / PI;
    }

    public static double random() {
        return randomImpl();
    }

    public static native double sin(double a);

    public static native double cos(double a);

    public static native double tan(double a);

    public static native double asin(double a);

    public static native double acos(double a);

    public static native double atan(double a);

    public static native double atan2(double y, double x);

    public static native double sinh(double a);

    public static native double cosh(double a);

    public static native double tanh(double a);

    public static native double exp(double a);

    public static native double log(double a);

    public static native double log10(double a);

    public static native double log1p(double x);

    public static native double expm1(double x);

    public static double copySign(double magnitude, double sign) {
        long magBits = Double.doubleToRawLongBits(magnitude) & 0x7FFFFFFFFFFFFFFFL;
        long signBit = Double.doubleToRawLongBits(sign) & 0x8000000000000000L;
        return Double.longBitsToDouble(magBits | signBit);
    }

    public static float copySign(float magnitude, float sign) {
        int magBits = Float.floatToRawIntBits(magnitude) & 0x7FFFFFFF;
        int signBit = Float.floatToRawIntBits(sign) & 0x80000000;
        return Float.intBitsToFloat(magBits | signBit);
    }

    public static native double sqrt(double a);

    public static native double cbrt(double a);

    public static native double pow(double a, double b);

    public static native double ceil(double a);

    public static native double floor(double a);

    public static native double rint(double a);

    public static native double hypot(double x, double y);

    public static native double IEEEremainder(double f1, double f2);

    private static native double randomImpl();
}
