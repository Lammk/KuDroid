package android.widget;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.drawable.Drawable;
import android.util.AttributeSet;
import android.view.MotionEvent;

public class SeekBar extends ProgressBar {
    public interface OnSeekBarChangeListener {
        void onProgressChanged(SeekBar seekBar, int progress, boolean fromUser);
        void onStartTrackingTouch(SeekBar seekBar);
        void onStopTrackingTouch(SeekBar seekBar);
    }

    private OnSeekBarChangeListener mOnSeekBarChangeListener;
    private Drawable mThumb;
    private int mThumbOffset;
    private boolean mSplitTrack;
    private int mKeyProgressIncrement = 1;
    private boolean mIsDragging;
    private final Paint mThumbPaint = new Paint(1);

    public SeekBar(Context context) {
        this(context, null);
    }

    public SeekBar(Context context, AttributeSet attrs) {
        this(context, attrs, 0);
    }

    public SeekBar(Context context, AttributeSet attrs, int defStyleAttr) {
        this(context, attrs, defStyleAttr, 0);
    }

    public SeekBar(Context context, AttributeSet attrs, int defStyleAttr, int defStyleRes) {
        super(context, attrs, defStyleAttr, defStyleRes);
        setIndeterminate(false);
        setFocusable(true);
        setClickable(true);
    }

    @Override
    protected boolean isHorizontalStyle() {
        return true;
    }

    @Override
    protected int defaultDesiredHeightPx(float dp) {
        return Math.round(32f * dp);
    }

    public void setOnSeekBarChangeListener(OnSeekBarChangeListener l) {
        mOnSeekBarChangeListener = l;
    }

    public void setThumb(Drawable thumb) {
        mThumb = thumb;
        invalidate();
    }

    public Drawable getThumb() { return mThumb; }

    public int getThumbOffset() { return mThumbOffset; }

    public void setThumbOffset(int thumbOffset) {
        mThumbOffset = thumbOffset;
        invalidate();
    }

    public void setSplitTrack(boolean splitTrack) { mSplitTrack = splitTrack; }
    public boolean getSplitTrack() { return mSplitTrack; }

    public void setKeyProgressIncrement(int increment) {
        mKeyProgressIncrement = Math.max(1, Math.abs(increment));
    }

    public int getKeyProgressIncrement() { return mKeyProgressIncrement; }

    @Override
    protected void onProgressRefresh(float scale, boolean fromUser, int progress) {
        super.onProgressRefresh(scale, fromUser, progress);
        if (mOnSeekBarChangeListener != null) {
            mOnSeekBarChangeListener.onProgressChanged(this, progress, fromUser);
        }
    }

    @Override
    protected synchronized void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        if (canvas == null || isIndeterminate()) return;
        int padL = getPaddingLeft();
        int padT = getPaddingTop();
        int availW = getWidth() - padL - getPaddingRight();
        int availH = getHeight() - padT - getPaddingBottom();
        if (availW <= 0 || availH <= 0) return;

        float ratio = getProgressRatio();
        float cx = padL + availW * ratio;
        float cy = padT + availH * 0.5f;

        if (mThumb != null) {
            int tw = mThumb.getIntrinsicWidth() > 0 ? mThumb.getIntrinsicWidth() : availH / 2;
            int th = mThumb.getIntrinsicHeight() > 0 ? mThumb.getIntrinsicHeight() : availH / 2;
            int left = Math.round(cx) - tw / 2;
            int top = Math.round(cy) - th / 2;
            mThumb.setBounds(left, top, left + tw, top + th);
            mThumb.draw(canvas);
            return;
        }

        float dp = getResources().getDisplayMetrics().density;
        if (dp <= 0f) dp = 1f;
        float radius = (mIsDragging || isPressed() ? 9f : 7f) * dp;
        mThumbPaint.setStyle(Paint.Style.FILL);
        mThumbPaint.setColor(resolveActiveColor());
        canvas.drawCircle(cx, cy, radius, mThumbPaint);
    }

    private void trackTouchEvent(MotionEvent event) {
        int w = getWidth();
        int padL = getPaddingLeft();
        int padR = getPaddingRight();
        int avail = w - padL - padR;
        float scale;
        float x = event.getX();
        if (avail <= 0) {
            scale = 0f;
        } else if (x <= padL) {
            scale = 0f;
        } else if (x >= w - padR) {
            scale = 1f;
        } else {
            scale = (x - padL) / (float) avail;
        }
        int min = getMin();
        int max = getMax();
        int target = Math.round(min + scale * (max - min));
        setProgressInternal(target, true);
    }

    private void startTrackingTouch() {
        mIsDragging = true;
        if (mOnSeekBarChangeListener != null) {
            mOnSeekBarChangeListener.onStartTrackingTouch(this);
        }
    }

    private void stopTrackingTouch() {
        if (mIsDragging) {
            mIsDragging = false;
            if (mOnSeekBarChangeListener != null) {
                mOnSeekBarChangeListener.onStopTrackingTouch(this);
            }
        }
    }

    @Override
    public boolean onTouchEvent(MotionEvent event) {
        if (!isEnabled() || event == null) return false;
        int action = event.getActionMasked();
        switch (action) {
            case MotionEvent.ACTION_DOWN:
                setPressed(true);
                if (getParent() != null) {
                    getParent().requestDisallowInterceptTouchEvent(true);
                }
                startTrackingTouch();
                trackTouchEvent(event);
                invalidate();
                return true;
            case MotionEvent.ACTION_MOVE:
                if (mIsDragging) {
                    trackTouchEvent(event);
                } else {
                    startTrackingTouch();
                    trackTouchEvent(event);
                }
                return true;
            case MotionEvent.ACTION_UP:
                if (mIsDragging) {
                    trackTouchEvent(event);
                    stopTrackingTouch();
                    setPressed(false);
                } else {
                    startTrackingTouch();
                    trackTouchEvent(event);
                    stopTrackingTouch();
                    setPressed(false);
                }
                invalidate();
                return true;
            case MotionEvent.ACTION_CANCEL:
                stopTrackingTouch();
                setPressed(false);
                invalidate();
                return true;
            default:
                return true;
        }
    }
}
