package android.graphics;

public class SweepGradient extends Shader {
    private final float mCx, mCy;
    private final int[] mColors;
    private final float[] mPositions;

    public SweepGradient(float cx, float cy, int[] colors, float[] positions) {
        mCx = cx;
        mCy = cy;
        mColors = gradientColors(colors);
        mPositions = gradientPositions(positions, mColors.length);
    }

    public SweepGradient(float cx, float cy, long[] colors, float[] positions) {
        this(cx, cy, gradientColors(colors), positions);
    }

    public SweepGradient(float cx, float cy, int color0, int color1) {
        this(cx, cy, new int[] {color0, color1}, null);
    }

    public SweepGradient(float cx, float cy, long color0, long color1) {
        this(cx, cy, Color.toArgb(color0), Color.toArgb(color1));
    }

    @Override int nativeKind() { return KIND_SWEEP; }

    @Override void nativeGeometry(float[] out) {
        out[0] = mCx;
        out[1] = mCy;
        out[2] = 0f;
        out[3] = 0f;
    }

    @Override int[] nativeColors() { return mColors; }
    @Override float[] nativePositions() { return mPositions; }
}
