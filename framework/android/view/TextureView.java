package android.view;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Matrix;
import android.graphics.Rect;
import android.graphics.SurfaceTexture;
import android.util.AttributeSet;

public class TextureView extends View {
    public interface SurfaceTextureListener {
        void onSurfaceTextureAvailable(SurfaceTexture surface, int width, int height);
        void onSurfaceTextureSizeChanged(SurfaceTexture surface, int width, int height);
        boolean onSurfaceTextureDestroyed(SurfaceTexture surface);
        void onSurfaceTextureUpdated(SurfaceTexture surface);
    }

    private SurfaceTexture mSurface;
    private SurfaceTextureListener mListener;
    private boolean mOpaque = true;
    private final Matrix mTransform = new Matrix();

    public TextureView(Context context) {
        super(context);
    }

    public TextureView(Context context, AttributeSet attrs) {
        super(context, attrs);
    }

    public TextureView(Context context, AttributeSet attrs, int defStyleAttr) {
        super(context, attrs, defStyleAttr);
    }

    public TextureView(Context context, AttributeSet attrs, int defStyleAttr, int defStyleRes) {
        super(context, attrs, defStyleAttr, defStyleRes);
    }

    @Override
    public boolean isOpaque() {
        return mOpaque;
    }

    public void setOpaque(boolean opaque) {
        mOpaque = opaque;
    }

    public boolean isAvailable() {
        return mSurface != null;
    }

    public SurfaceTexture getSurfaceTexture() {
        return mSurface;
    }

    public void setSurfaceTexture(SurfaceTexture surfaceTexture) {
        if (surfaceTexture == null) throw new NullPointerException("surfaceTexture must not be null");
        mSurface = surfaceTexture;
    }

    public SurfaceTextureListener getSurfaceTextureListener() {
        return mListener;
    }

    public void setSurfaceTextureListener(SurfaceTextureListener listener) {
        mListener = listener;
    }

    public void setTransform(Matrix transform) {
        if (transform == null) mTransform.reset();
        else mTransform.set(transform);
    }

    public Matrix getTransform(Matrix transform) {
        if (transform == null) transform = new Matrix();
        transform.set(mTransform);
        return transform;
    }

    public Bitmap getBitmap() {
        return getBitmap(getWidth(), getHeight());
    }

    public Bitmap getBitmap(int width, int height) {
        if (!isAvailable() || width <= 0 || height <= 0) return null;
        return Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888);
    }

    public Bitmap getBitmap(Bitmap bitmap) {
        return bitmap;
    }

    public Canvas lockCanvas() {
        return lockCanvas(null);
    }

    public Canvas lockCanvas(Rect dirty) {
        if (!isAvailable()) return null;
        return new Canvas();
    }

    public void unlockCanvasAndPost(Canvas canvas) {}
}
