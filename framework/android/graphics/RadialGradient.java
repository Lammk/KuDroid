package android.graphics;

public class RadialGradient extends Shader {
    private final float mX, mY, mRadius;
    private final int[] mColors;
    private final float[] mPositions;
    private final TileMode mTileMode;

    public RadialGradient(float centerX, float centerY, float radius, int[] colors,
            float[] stops, TileMode tileMode) {
        if (radius <= 0) throw new IllegalArgumentException("radius must be > 0");
        mX = centerX;
        mY = centerY;
        mRadius = radius;
        mColors = gradientColors(colors);
        mPositions = gradientPositions(stops, mColors.length);
        mTileMode = tileMode;
    }

    public RadialGradient(float centerX, float centerY, float radius, long[] colors,
            float[] stops, TileMode tileMode) {
        this(centerX, centerY, radius, gradientColors(colors), stops, tileMode);
    }

    public RadialGradient(float centerX, float centerY, float radius, int centerColor,
            int edgeColor, TileMode tileMode) {
        this(centerX, centerY, radius, new int[] {centerColor, edgeColor}, null, tileMode);
    }

    public RadialGradient(float centerX, float centerY, float radius, long centerColor,
            long edgeColor, TileMode tileMode) {
        this(centerX, centerY, radius, Color.toArgb(centerColor), Color.toArgb(edgeColor), tileMode);
    }

    @Override int nativeKind() { return KIND_RADIAL; }

    @Override void nativeGeometry(float[] out) {
        out[0] = mX;
        out[1] = mY;
        out[2] = mRadius;
        out[3] = 0f;
    }

    @Override int[] nativeColors() { return mColors; }
    @Override float[] nativePositions() { return mPositions; }
    @Override int nativeTiles() { return tileCode(mTileMode); }
}
