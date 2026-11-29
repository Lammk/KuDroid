package android.widget;

import android.content.Context;
import android.content.res.ColorStateList;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.drawable.Drawable;
import android.util.AttributeSet;
import android.view.View;

public class ProgressBar extends View {
    private static final String ANDROID_NS = "http://schemas.android.com/apk/res/android";

    private int mMin = 0;
    private int mMax = 100;
    private int mProgress = 0;
    private int mSecondaryProgress = 0;
    private boolean mIndeterminate = false;
    private boolean mOnlyIndeterminate = false;
    private boolean mHorizontalExplicit = false;
    private Drawable mProgressDrawable;
    private Drawable mIndeterminateDrawable;
    private ColorStateList mProgressTintList;
    private ColorStateList mIndeterminateTintList;
    private final Paint mPaint = new Paint(1);
    private boolean mTickPending;

    public ProgressBar(Context context) {
        this(context, null);
    }

    public ProgressBar(Context context, AttributeSet attrs) {
        this(context, attrs, 0);
    }

    public ProgressBar(Context context, AttributeSet attrs, int defStyleAttr) {
        this(context, attrs, defStyleAttr, 0);
    }

    public ProgressBar(Context context, AttributeSet attrs, int defStyleAttr, int defStyleRes) {
        super(context, attrs, defStyleAttr, defStyleRes);
        if (attrs != null) {
            mMax = Math.max(1, attrs.getAttributeIntValue(ANDROID_NS, "max", mMax));
            mMin = attrs.getAttributeIntValue(ANDROID_NS, "min", mMin);
            if (mMin > mMax) mMin = mMax;
            int prog = attrs.getAttributeIntValue(ANDROID_NS, "progress", mProgress);
            mProgress = Math.max(mMin, Math.min(prog, mMax));
            int sec = attrs.getAttributeIntValue(ANDROID_NS, "secondaryProgress", mSecondaryProgress);
            mSecondaryProgress = Math.max(mMin, Math.min(sec, mMax));
            mOnlyIndeterminate = attrs.getAttributeBooleanValue(ANDROID_NS, "indeterminateOnly", false);
            mIndeterminate = mOnlyIndeterminate
                    || attrs.getAttributeBooleanValue(ANDROID_NS, "indeterminate", false);
            if (attrs.getAttributeValue(ANDROID_NS, "progress") != null
                    || attrs.getAttributeValue(ANDROID_NS, "max") != null) {
                if (!mIndeterminate) mHorizontalExplicit = true;
            }
        }
    }

    protected boolean isHorizontalStyle() {
        if (mHorizontalExplicit) return true;
        if (!mIndeterminate && (mProgress > mMin || mSecondaryProgress > mMin)) return true;
        int w = getWidth() > 0 ? getWidth() : getMeasuredWidth();
        int h = getHeight() > 0 ? getHeight() : getMeasuredHeight();
        return !mIndeterminate && w > h * 2 && h > 0;
    }

    public synchronized void setIndeterminate(boolean indeterminate) {
        if (!mOnlyIndeterminate && mIndeterminate != indeterminate) {
            mIndeterminate = indeterminate;
            invalidate();
        }
    }

    public synchronized boolean isIndeterminate() { return mIndeterminate; }

    public synchronized int getProgress() { return mIndeterminate ? 0 : mProgress; }

    public synchronized void setProgress(int progress) {
        setProgress(progress, false);
    }

    public synchronized void setProgress(int progress, boolean animate) {
        if (mIndeterminate) return;
        int clamped = Math.max(mMin, Math.min(progress, mMax));
        if (clamped != mProgress) {
            mProgress = clamped;
            onProgressRefresh(getProgressRatio(), false, mProgress);
            invalidate();
        }
    }

    protected void onProgressRefresh(float scale, boolean fromUser, int progress) {}

    void setProgressInternal(int progress, boolean fromUser) {
        int clamped = Math.max(mMin, Math.min(progress, mMax));
        if (clamped != mProgress) {
            mProgress = clamped;
            onProgressRefresh(getProgressRatio(), fromUser, mProgress);
            invalidate();
        }
    }

    float getProgressRatio() {
        int range = mMax - mMin;
        return range > 0 ? (mProgress - mMin) / (float) range : 0f;
    }

    public synchronized void incrementProgressBy(int diff) {
        setProgress(mProgress + diff);
    }

    public synchronized void incrementSecondaryProgressBy(int diff) {
        setSecondaryProgress(mSecondaryProgress + diff);
    }

    public synchronized int getSecondaryProgress() { return mIndeterminate ? 0 : mSecondaryProgress; }

    public synchronized void setSecondaryProgress(int secondaryProgress) {
        if (mIndeterminate) return;
        int clamped = Math.max(mMin, Math.min(secondaryProgress, mMax));
        if (clamped != mSecondaryProgress) {
            mSecondaryProgress = clamped;
            invalidate();
        }
    }

    public synchronized int getMin() { return mMin; }

    public synchronized void setMin(int min) {
        if (min > mMax) min = mMax;
        if (mMin != min) {
            mMin = min;
            if (mProgress < mMin) mProgress = mMin;
            invalidate();
        }
    }

    public synchronized int getMax() { return mMax; }

    public synchronized void setMax(int max) {
        if (max < mMin) max = mMin;
        if (mMax != max) {
            mMax = max;
            if (mProgress > mMax) mProgress = mMax;
            if (mSecondaryProgress > mMax) mSecondaryProgress = mMax;
            invalidate();
        }
    }

    public void setProgressDrawable(Drawable d) {
        mProgressDrawable = d;
        invalidate();
    }

    public Drawable getProgressDrawable() { return mProgressDrawable; }

    public void setIndeterminateDrawable(Drawable d) {
        mIndeterminateDrawable = d;
        invalidate();
    }

    public Drawable getIndeterminateDrawable() { return mIndeterminateDrawable; }

    public void setProgressTintList(ColorStateList tint) {
        mProgressTintList = tint;
        invalidate();
    }

    public ColorStateList getProgressTintList() { return mProgressTintList; }

    public void setIndeterminateTintList(ColorStateList tint) {
        mIndeterminateTintList = tint;
        invalidate();
    }

    public ColorStateList getIndeterminateTintList() { return mIndeterminateTintList; }

    protected int resolveActiveColor() {
        ColorStateList list = mIndeterminate ? mIndeterminateTintList : mProgressTintList;
        if (list != null) {
            return list.getColorForState(getDrawableState(), list.getDefaultColor());
        }
        return 0xFFFF8800;
    }

    protected int defaultDesiredWidthPx(float dp) {
        return Math.round(48f * dp);
    }

    protected int defaultDesiredHeightPx(float dp) {
        return Math.round((isHorizontalStyle() ? 16f : 48f) * dp);
    }

    @Override
    protected synchronized void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
        float dp = getResources().getDisplayMetrics().density;
        if (dp <= 0f) dp = 1f;
        int dw = Math.max(getSuggestedMinimumWidth(), defaultDesiredWidthPx(dp));
        int dh = Math.max(getSuggestedMinimumHeight(), defaultDesiredHeightPx(dp));
        Drawable d = mIndeterminate ? mIndeterminateDrawable : mProgressDrawable;
        if (d != null) {
            if (d.getIntrinsicWidth() > 0) dw = Math.max(dw, d.getIntrinsicWidth());
            if (d.getIntrinsicHeight() > 0) dh = Math.max(dh, d.getIntrinsicHeight());
        }
        dw += getPaddingLeft() + getPaddingRight();
        dh += getPaddingTop() + getPaddingBottom();
        setMeasuredDimension(
                resolveSizeAndState(dw, widthMeasureSpec, 0),
                resolveSizeAndState(dh, heightMeasureSpec, 0));
    }

    @Override
    protected synchronized void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        if (canvas == null) return;
        int w = getWidth();
        int h = getHeight();
        int padL = getPaddingLeft();
        int padT = getPaddingTop();
        int availW = w - padL - getPaddingRight();
        int availH = h - padT - getPaddingBottom();
        if (availW <= 0 || availH <= 0) return;

        Drawable custom = mIndeterminate ? mIndeterminateDrawable : mProgressDrawable;
        if (custom != null) {
            custom.setBounds(padL, padT, padL + availW, padT + availH);
            if (!mIndeterminate) {
                custom.setLevel(Math.round(getProgressRatio() * 10000f));
            }
            custom.draw(canvas);
            return;
        }

        float dp = getResources().getDisplayMetrics().density;
        if (dp <= 0f) dp = 1f;
        int activeColor = resolveActiveColor();

        if (isHorizontalStyle()) {
            float barH = Math.max(2f, 4f * dp);
            float cy = padT + availH * 0.5f;
            float top = cy - barH * 0.5f;
            float bottom = cy + barH * 0.5f;
            float r = barH * 0.5f;

            mPaint.setStyle(Paint.Style.FILL);
            mPaint.setColor(0x38888888);
            canvas.drawRoundRect(padL, top, padL + availW, bottom, r, r, mPaint);

            int range = mMax - mMin;
            if (!mIndeterminate && range > 0) {
                if (mSecondaryProgress > mMin) {
                    float secRatio = Math.max(0f, Math.min(1f, (mSecondaryProgress - mMin) / (float) range));
                    mPaint.setColor((0x66 << 24) | (activeColor & 0x00FFFFFF));
                    canvas.drawRoundRect(padL, top, padL + availW * secRatio, bottom, r, r, mPaint);
                }
                float ratio = getProgressRatio();
                if (ratio > 0f) {
                    mPaint.setColor(activeColor);
                    canvas.drawRoundRect(padL, top, padL + availW * ratio, bottom, r, r, mPaint);
                }
            } else if (mIndeterminate) {
                float phase = ((android.os.SystemClock.uptimeMillis() % 1200L) / 1200f);
                float segW = availW * 0.35f;
                float segLeft = padL + (availW + segW) * phase - segW;
                float clampedL = Math.max(padL, segLeft);
                float clampedR = Math.min(padL + availW, segLeft + segW);
                if (clampedR > clampedL) {
                    mPaint.setColor(activeColor);
                    canvas.drawRoundRect(clampedL, top, clampedR, bottom, r, r, mPaint);
                }
                scheduleIndeterminateFrame();
            }
            return;
        }

        float size = Math.min(availW, availH);
        float stroke = Math.max(2f, Math.min(size * 0.10f, 4f * dp));
        float cx = padL + availW * 0.5f;
        float cy = padT + availH * 0.5f;
        float radius = Math.max(1f, (size - stroke) * 0.5f);
        float left = cx - radius;
        float top = cy - radius;
        float right = cx + radius;
        float bottom = cy + radius;

        mPaint.setStyle(Paint.Style.STROKE);
        mPaint.setStrokeWidth(stroke);
        mPaint.setColor(0x28888888);
        canvas.drawOval(left, top, right, bottom, mPaint);

        mPaint.setColor(activeColor);
        if (mIndeterminate) {
            float angle = ((android.os.SystemClock.uptimeMillis() / 4L) % 360L);
            canvas.drawArc(left, top, right, bottom, angle - 90f, 270f, false, mPaint);
            scheduleIndeterminateFrame();
        } else {
            float sweep = 360f * getProgressRatio();
            if (sweep > 0f) {
                canvas.drawArc(left, top, right, bottom, -90f, sweep, false, mPaint);
            }
        }
    }

    private void scheduleIndeterminateFrame() {
        if (mTickPending || !isAttachedToWindow() || !isShown() || !Canvas.isSurfaceReady()) {
            return;
        }
        mTickPending = true;
        postDelayed(new Runnable() {
            @Override
            public void run() {
                mTickPending = false;
                if (mIndeterminate && isAttachedToWindow() && isShown()) {
                    invalidate();
                }
            }
        }, 48L);
    }
}
