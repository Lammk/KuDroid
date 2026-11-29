package java.util.concurrent;

import java.util.Random;

/** A random number generator isolated to the current thread. */
public class ThreadLocalRandom extends Random {
    private static final ThreadLocal<ThreadLocalRandom> LOCAL = new ThreadLocal<ThreadLocalRandom>() {
        @Override
        protected ThreadLocalRandom initialValue() {
            return new ThreadLocalRandom();
        }
    };

    private boolean initialized;

    private ThreadLocalRandom() {
        super(System.nanoTime() ^ Thread.currentThread().getId() * 0x9E3779B97F4A7C15L);
        initialized = true;
    }

    public static ThreadLocalRandom current() {
        return LOCAL.get();
    }

    /** The seed cannot be set, as on Android. */
    @Override
    public void setSeed(long seed) {
        if (initialized) throw new UnsupportedOperationException();
        super.setSeed(seed);
    }

    public int nextInt(int origin, int bound) {
        if (origin >= bound) throw new IllegalArgumentException("bound must be greater than origin");
        final int range = bound - origin;
        if (range > 0) return origin + nextInt(range);
        int r;
        do {
            r = nextInt();
        } while (r < origin || r >= bound);
        return r;
    }

    public long nextLong(long bound) {
        if (bound <= 0) throw new IllegalArgumentException("bound must be positive");
        return nextLong(0, bound);
    }

    public long nextLong(long origin, long bound) {
        if (origin >= bound) throw new IllegalArgumentException("bound must be greater than origin");
        final long range = bound - origin;
        if (range > 0) {
            // Rejection sampling keeps the distribution uniform.
            long bits, value;
            do {
                bits = nextLong() >>> 1;
                value = bits % range;
            } while (bits - value + (range - 1) < 0);
            return origin + value;
        }
        long r;
        do {
            r = nextLong();
        } while (r < origin || r >= bound);
        return r;
    }

    public double nextDouble(double bound) {
        if (!(bound > 0.0)) throw new IllegalArgumentException("bound must be positive");
        final double r = nextDouble() * bound;
        return r < bound ? r : Double.longBitsToDouble(Double.doubleToLongBits(bound) - 1);
    }

    public double nextDouble(double origin, double bound) {
        if (!(origin < bound)) throw new IllegalArgumentException("bound must be greater than origin");
        final double r = origin + nextDouble() * (bound - origin);
        return r < bound ? r : Double.longBitsToDouble(Double.doubleToLongBits(bound) - 1);
    }
}
