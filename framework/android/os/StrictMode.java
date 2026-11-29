package android.os;

public class StrictMode {
    private static volatile ThreadPolicy threadPolicy = ThreadPolicy.LAX;
    private static volatile VmPolicy vmPolicy = VmPolicy.LAX;

    public StrictMode() {}

    public static ThreadPolicy getThreadPolicy() { return threadPolicy; }

    public static void setThreadPolicy(ThreadPolicy policy) {
        if (policy == null) throw new NullPointerException("policy == null");
        threadPolicy = policy;
    }

    public static ThreadPolicy allowThreadDiskWrites() {
        ThreadPolicy oldPolicy = threadPolicy;
        threadPolicy = ThreadPolicy.LAX;
        return oldPolicy;
    }

    public static ThreadPolicy allowThreadDiskReads() {
        ThreadPolicy oldPolicy = threadPolicy;
        threadPolicy = ThreadPolicy.LAX;
        return oldPolicy;
    }

    public static void noteSlowCall(String name) {}

    public static VmPolicy getVmPolicy() { return vmPolicy; }

    public static void setVmPolicy(VmPolicy policy) {
        if (policy == null) throw new NullPointerException("policy == null");
        vmPolicy = policy;
    }

    public static final class ThreadPolicy {
        public static final ThreadPolicy LAX = new ThreadPolicy();

        public ThreadPolicy() {}

        public static final class Builder {
            public Builder() {}
            public Builder(ThreadPolicy policy) {}
            public Builder detectAll() { return this; }
            public Builder detectDiskReads() { return this; }
            public Builder detectDiskWrites() { return this; }
            public Builder detectNetwork() { return this; }
            public Builder detectCustomSlowCalls() { return this; }
            public Builder permitAll() { return this; }
            public Builder permitDiskReads() { return this; }
            public Builder permitDiskWrites() { return this; }
            public Builder permitNetwork() { return this; }
            public Builder penaltyLog() { return this; }
            public Builder penaltyDeath() { return this; }
            public ThreadPolicy build() { return new ThreadPolicy(); }
        }
    }

    public static class VmPolicy {
        public static final VmPolicy LAX = new VmPolicy();
        public VmPolicy() {}

        public static final class Builder {
            public Builder() {}
            public Builder(VmPolicy base) {}
            public Builder detectAll() { return this; }
            public Builder detectActivityLeaks() { return this; }
            public Builder detectLeakedClosableObjects() { return this; }
            public Builder detectLeakedSqlLiteObjects() { return this; }
            public Builder penaltyLog() { return this; }
            public Builder penaltyDeath() { return this; }
            public VmPolicy build() { return new VmPolicy(); }
        }
    }

    public static class Builder {
        public Builder() {}
    }
}
