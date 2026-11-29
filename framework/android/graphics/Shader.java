package android.graphics;

public class Shader {
    public enum TileMode {
        CLAMP(0), REPEAT(1), MIRROR(2), DECAL(3);
        TileMode(int nativeInt) { this.nativeInt = nativeInt; }
        final int nativeInt;
    }

    // Native shader kinds, matching kudroid::ShaderKind.
    static final int KIND_NONE = 0;
    static final int KIND_LINEAR = 1;
    static final int KIND_RADIAL = 2;
    static final int KIND_SWEEP = 3;
    static final int KIND_BITMAP = 4;

    private Matrix mLocalMatrix;

    public Shader() {}

    public boolean getLocalMatrix(Matrix localM) {
        if (mLocalMatrix != null && localM != null) {
            localM.set(mLocalMatrix);
            return !mLocalMatrix.isIdentity();
        }
        return false;
    }

    public void setLocalMatrix(Matrix localM) {
        if (localM == null || localM.isIdentity()) {
            mLocalMatrix = null;
        } else {
            if (mLocalMatrix == null) {
                mLocalMatrix = new Matrix();
            }
            mLocalMatrix.set(localM);
        }
    }

    Matrix localMatrix() {
        return mLocalMatrix;
    }

    /** Native kind, or KIND_NONE when the shader cannot be evaluated. */
    int nativeKind() {
        return KIND_NONE;
    }

    /** Geometry for the native evaluator: linear x0,y0,x1,y1; radial cx,cy,r; sweep cx,cy. */
    void nativeGeometry(float[] out) {}

    int[] nativeColors() {
        return null;
    }

    float[] nativePositions() {
        return null;
    }

    /** Tile modes packed as tileX | tileY << 4, using CLAMP/REPEAT/MIRROR. */
    int nativeTiles() {
        return 0;
    }

    static int tileCode(TileMode mode) {
        return mode == TileMode.REPEAT ? 1 : mode == TileMode.MIRROR ? 2 : 0;
    }

    static int[] gradientColors(int[] colors) {
        if (colors == null) throw new NullPointerException("colors must not be null");
        if (colors.length < 2) throw new IllegalArgumentException("needs >= 2 number of colors");
        return colors.clone();
    }

    static int[] gradientColors(long[] colors) {
        if (colors == null) throw new NullPointerException("colors must not be null");
        if (colors.length < 2) throw new IllegalArgumentException("needs >= 2 number of colors");
        final int[] out = new int[colors.length];
        for (int i = 0; i < colors.length; i++) out[i] = Color.toArgb(colors[i]);
        return out;
    }

    static float[] gradientPositions(float[] positions, int colorCount) {
        if (positions == null) return null;
        if (positions.length != colorCount) {
            throw new IllegalArgumentException("color and position arrays must be of equal length");
        }
        return positions.clone();
    }
}
