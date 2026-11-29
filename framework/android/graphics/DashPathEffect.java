package android.graphics;

/** Dashed stroke path effect. */
public class DashPathEffect extends PathEffect {
    private final float[] mIntervals;
    private final float mPhase;

    public DashPathEffect(float[] intervals, float phase) {
        if (intervals == null || intervals.length < 2) {
            throw new ArrayIndexOutOfBoundsException("intervals must have at least 2 entries");
        }
        mIntervals = intervals.clone();
        mPhase = phase;
    }

    public float[] getIntervals() { return mIntervals.clone(); }
    public float getPhase() { return mPhase; }
}
