package android.os;

/** A condition that threads block on until another thread opens it. */
public class ConditionVariable {
    private volatile boolean mCondition;

    public ConditionVariable() {
        mCondition = false;
    }

    public ConditionVariable(boolean state) {
        mCondition = state;
    }

    public void open() {
        synchronized (this) {
            final boolean old = mCondition;
            mCondition = true;
            if (!old) notifyAll();
        }
    }

    public void close() {
        synchronized (this) {
            mCondition = false;
        }
    }

    public void block() {
        synchronized (this) {
            while (!mCondition) {
                try {
                    wait();
                } catch (InterruptedException ignored) {
                }
            }
        }
    }

    /** Waits up to |timeoutMs|; returns whether the condition was opened. */
    public boolean block(long timeoutMs) {
        if (timeoutMs == 0) {
            block();
            return true;
        }
        synchronized (this) {
            final long deadline = SystemClock.elapsedRealtime() + timeoutMs;
            long now = SystemClock.elapsedRealtime();
            while (!mCondition && now < deadline) {
                try {
                    wait(deadline - now);
                } catch (InterruptedException ignored) {
                }
                now = SystemClock.elapsedRealtime();
            }
            return mCondition;
        }
    }
}
