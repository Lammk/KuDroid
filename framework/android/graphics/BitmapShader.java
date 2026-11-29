package android.graphics;

public class BitmapShader extends Shader {
    public final Bitmap mBitmap;
    private final TileMode mTileX;
    private final TileMode mTileY;

    public BitmapShader(Bitmap bitmap, TileMode tileX, TileMode tileY) {
        if (bitmap == null) throw new IllegalArgumentException("Bitmap must be non-null");
        mBitmap = bitmap;
        mTileX = tileX;
        mTileY = tileY;
    }

    @Override int nativeKind() {
        return mBitmap.isRecycled() ? KIND_NONE : KIND_BITMAP;
    }

    @Override int nativeTiles() {
        return tileCode(mTileX) | tileCode(mTileY) << 4;
    }
}
