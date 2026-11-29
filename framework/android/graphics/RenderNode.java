package android.graphics;

import java.util.ArrayList;
import java.util.concurrent.atomic.AtomicLong;

/**
 * Display-list layer node (API 29+) storing geometry, transform, outline clip, and recorded commands.
 */
public final class RenderNode {
    private static final AtomicLong sNextId = new AtomicLong(1);

    private final String mName;
    private final long mUniqueId;

    private int mLeft;
    private int mTop;
    private int mRight;
    private int mBottom;

    private float mAlpha = 1.0f;
    private float mTranslationX;
    private float mTranslationY;
    private float mTranslationZ;
    private float mElevation;
    private float mScaleX = 1.0f;
    private float mScaleY = 1.0f;
    private float mRotationZ;
    private float mRotationX;
    private float mRotationY;
    private float mPivotX;
    private float mPivotY;
    private boolean mPivotExplicit;
    private float mCameraDistance = 8.0f;

    private boolean mHasPosition;
    private boolean mClipToBounds = true;
    private boolean mClipToOutline;
    private boolean mHasOverlappingRendering = true;
    private boolean mForceDarkAllowed = true;
    private int mAmbientShadowColor = 0xFF000000;
    private int mSpotShadowColor = 0xFF000000;

    private Outline mOutline;
    private RecordingCanvas mActiveRecording;
    private ArrayList<RecordingCanvas.DrawOp> mDisplayList;

    public RenderNode(String name) {
        mName = name;
        mUniqueId = sNextId.getAndIncrement();
    }

    public String getName() {
        return mName;
    }

    public long getUniqueId() {
        return mUniqueId;
    }

    public RecordingCanvas beginRecording() {
        return beginRecording(getWidth(), getHeight());
    }

    public RecordingCanvas beginRecording(int width, int height) {
        if (mActiveRecording != null) {
            throw new IllegalStateException("Recording already started on this RenderNode");
        }
        mActiveRecording = new RecordingCanvas(width, height);
        return mActiveRecording;
    }

    public void endRecording() {
        if (mActiveRecording == null) return;
        mDisplayList = mActiveRecording.finishRecording();
        mActiveRecording = null;
    }

    public boolean hasDisplayList() {
        return mDisplayList != null;
    }

    public void discardDisplayList() {
        mDisplayList = null;
        mActiveRecording = null;
    }

    public boolean setPosition(int left, int top, int right, int bottom) {
        if (mHasPosition && mLeft == left && mTop == top && mRight == right && mBottom == bottom) return false;
        mHasPosition = true;
        mLeft = left;
        mTop = top;
        mRight = right;
        mBottom = bottom;
        return true;
    }

    public boolean setPosition(Rect position) {
        if (position == null) return false;
        return setPosition(position.left, position.top, position.right, position.bottom);
    }

    public boolean offsetLeftAndRight(int offset) {
        if (offset == 0) return false;
        mLeft += offset;
        mRight += offset;
        return true;
    }

    public boolean offsetTopAndBottom(int offset) {
        if (offset == 0) return false;
        mTop += offset;
        mBottom += offset;
        return true;
    }

    public int getLeft() { return mLeft; }
    public int getTop() { return mTop; }
    public int getRight() { return mRight; }
    public int getBottom() { return mBottom; }
    public int getWidth() { return Math.max(0, mRight - mLeft); }
    public int getHeight() { return Math.max(0, mBottom - mTop); }

    public boolean setAlpha(float alpha) {
        if (mAlpha == alpha) return false;
        mAlpha = alpha;
        return true;
    }

    public float getAlpha() { return mAlpha; }

    public boolean setHasOverlappingRendering(boolean hasOverlappingRendering) {
        if (mHasOverlappingRendering == hasOverlappingRendering) return false;
        mHasOverlappingRendering = hasOverlappingRendering;
        return true;
    }

    public boolean hasOverlappingRendering() { return mHasOverlappingRendering; }

    public boolean setClipToBounds(boolean clipToBounds) {
        if (mClipToBounds == clipToBounds) return false;
        mClipToBounds = clipToBounds;
        return true;
    }

    public boolean getClipToBounds() { return mClipToBounds; }

    public boolean setClipToOutline(boolean clipToOutline) {
        if (mClipToOutline == clipToOutline) return false;
        mClipToOutline = clipToOutline;
        return true;
    }

    public boolean getClipToOutline() { return mClipToOutline; }

    public boolean setOutline(Outline outline) {
        if (outline == null || outline.isEmpty()) {
            mOutline = null;
        } else {
            mOutline = new Outline(outline);
        }
        return true;
    }

    public boolean setElevation(float lift) {
        if (mElevation == lift) return false;
        mElevation = lift;
        return true;
    }

    public float getElevation() { return mElevation; }

    public boolean setTranslationX(float translationX) {
        if (mTranslationX == translationX) return false;
        mTranslationX = translationX;
        return true;
    }

    public float getTranslationX() { return mTranslationX; }

    public boolean setTranslationY(float translationY) {
        if (mTranslationY == translationY) return false;
        mTranslationY = translationY;
        return true;
    }

    public float getTranslationY() { return mTranslationY; }

    public boolean setTranslationZ(float translationZ) {
        if (mTranslationZ == translationZ) return false;
        mTranslationZ = translationZ;
        return true;
    }

    public float getTranslationZ() { return mTranslationZ; }

    public boolean setScaleX(float scaleX) {
        if (mScaleX == scaleX) return false;
        mScaleX = scaleX;
        return true;
    }

    public float getScaleX() { return mScaleX; }

    public boolean setScaleY(float scaleY) {
        if (mScaleY == scaleY) return false;
        mScaleY = scaleY;
        return true;
    }

    public float getScaleY() { return mScaleY; }

    public boolean setRotationZ(float rotation) {
        if (mRotationZ == rotation) return false;
        mRotationZ = rotation;
        return true;
    }

    public float getRotationZ() { return mRotationZ; }

    public boolean setRotationX(float rotationX) {
        if (mRotationX == rotationX) return false;
        mRotationX = rotationX;
        return true;
    }

    public float getRotationX() { return mRotationX; }

    public boolean setRotationY(float rotationY) {
        if (mRotationY == rotationY) return false;
        mRotationY = rotationY;
        return true;
    }

    public float getRotationY() { return mRotationY; }

    public boolean setPivotX(float pivotX) {
        mPivotX = pivotX;
        mPivotExplicit = true;
        return true;
    }

    public float getPivotX() {
        return mPivotExplicit ? mPivotX : getWidth() * 0.5f;
    }

    public boolean setPivotY(float pivotY) {
        mPivotY = pivotY;
        mPivotExplicit = true;
        return true;
    }

    public float getPivotY() {
        return mPivotExplicit ? mPivotY : getHeight() * 0.5f;
    }

    public boolean resetPivot() {
        if (!mPivotExplicit) return false;
        mPivotExplicit = false;
        mPivotX = 0f;
        mPivotY = 0f;
        return true;
    }

    public boolean isPivotExplicitlySet() { return mPivotExplicit; }

    public boolean setCameraDistance(float distance) {
        if (mCameraDistance == distance) return false;
        mCameraDistance = distance;
        return true;
    }

    public float getCameraDistance() { return mCameraDistance; }

    public boolean setAmbientShadowColor(int color) {
        if (mAmbientShadowColor == color) return false;
        mAmbientShadowColor = color;
        return true;
    }

    public int getAmbientShadowColor() { return mAmbientShadowColor; }

    public boolean setSpotShadowColor(int color) {
        if (mSpotShadowColor == color) return false;
        mSpotShadowColor = color;
        return true;
    }

    public int getSpotShadowColor() { return mSpotShadowColor; }

    public boolean setForceDarkAllowed(boolean allow) {
        if (mForceDarkAllowed == allow) return false;
        mForceDarkAllowed = allow;
        return true;
    }

    public boolean isForceDarkAllowed() { return mForceDarkAllowed; }

    public boolean setProjectBackwards(boolean shouldProject) { return false; }
    public boolean setProjectionReceiver(boolean shouldReceive) { return false; }
    public boolean setUseCompositingLayer(boolean forceToLayer, Paint paint) { return true; }
    public boolean setRenderEffect(RenderEffect renderEffect) { return true; }

    public boolean hasIdentityMatrix() {
        return mTranslationX == 0f && mTranslationY == 0f
                && mScaleX == 1f && mScaleY == 1f && mRotationZ == 0f;
    }

    public void getMatrix(Matrix outMatrix) {
        if (outMatrix == null) return;
        outMatrix.reset();
        float px = getPivotX();
        float py = getPivotY();
        outMatrix.preTranslate(mTranslationX, mTranslationY);
        if (mRotationZ != 0f || mScaleX != 1f || mScaleY != 1f) {
            outMatrix.preTranslate(px, py);
            if (mRotationZ != 0f) outMatrix.preRotate(mRotationZ);
            if (mScaleX != 1f || mScaleY != 1f) outMatrix.preScale(mScaleX, mScaleY);
            outMatrix.preTranslate(-px, -py);
        }
    }

    public void getInverseMatrix(Matrix outMatrix) {
        if (outMatrix == null) return;
        Matrix m = new Matrix();
        getMatrix(m);
        if (!m.invert(outMatrix)) {
            outMatrix.reset();
        }
    }

    void drawOn(Canvas target) {
        if (target == null || mDisplayList == null || mAlpha <= 0f) return;
        final int saveCount = target.save();
        try {
            target.translate(mLeft + mTranslationX, mTop + mTranslationY);
            if (mRotationZ != 0f || mScaleX != 1f || mScaleY != 1f) {
                float px = getPivotX();
                float py = getPivotY();
                target.translate(px, py);
                if (mRotationZ != 0f) target.rotate(mRotationZ);
                if (mScaleX != 1f || mScaleY != 1f) target.scale(mScaleX, mScaleY);
                target.translate(-px, -py);
            }
            if (mClipToBounds && mHasPosition) {
                target.clipRect(0, 0, getWidth(), getHeight());
            }
            if (mClipToOutline && mOutline != null && !mOutline.isEmpty()) {
                if (mOutline.mMode == Outline.MODE_ROUND_RECT) {
                    target.clipRect(mOutline.mRect);
                } else if (mOutline.mMode == Outline.MODE_CONVEX_PATH && mOutline.mPath != null) {
                    target.clipPath(mOutline.mPath);
                }
            }
            if (mAlpha < 1.0f) {
                target.saveLayerAlpha(0f, 0f, getWidth(), getHeight(),
                        Math.max(0, Math.min(255, Math.round(mAlpha * 255f))));
            }
            ArrayList<RecordingCanvas.DrawOp> ops = mDisplayList;
            for (int i = 0, n = ops.size(); i < n; i++) {
                ops.get(i).apply(target);
            }
        } finally {
            target.restoreToCount(saveCount);
        }
    }
}
