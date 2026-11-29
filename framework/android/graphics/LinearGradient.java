package android.graphics;

public class LinearGradient extends Shader {
    private final float mX0, mY0, mX1, mY1;
    private final int[] mColors;
    private final float[] mPositions;
    private final TileMode mTileMode;

    public LinearGradient(float x0, float y0, float x1, float y1, int[] colors, float[] positions, TileMode tile) {
        mX0 = x0;
        mY0 = y0;
        mX1 = x1;
        mY1 = y1;
        mColors = gradientColors(colors);
        mPositions = gradientPositions(positions, mColors.length);
        mTileMode = tile;
    }

    public LinearGradient(float x0, float y0, float x1, float y1, long[] colors, float[] positions, TileMode tile) {
        this(x0, y0, x1, y1, gradientColors(colors), positions, tile);
    }

    public LinearGradient(float x0, float y0, float x1, float y1, int color0, int color1, TileMode tile) {
        this(x0, y0, x1, y1, new int[] {color0, color1}, null, tile);
    }

    public LinearGradient(float x0, float y0, float x1, float y1, long color0, long color1, TileMode tile) {
        this(x0, y0, x1, y1, Color.toArgb(color0), Color.toArgb(color1), tile);
    }

    @Override int nativeKind() { return KIND_LINEAR; }

    @Override void nativeGeometry(float[] out) {
        out[0] = mX0;
        out[1] = mY0;
        out[2] = mX1;
        out[3] = mY1;
    }

    @Override int[] nativeColors() { return mColors; }
    @Override float[] nativePositions() { return mPositions; }
    @Override int nativeTiles() { return tileCode(mTileMode); }
}
