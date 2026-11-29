package android.widget;

import android.content.Context;
import android.content.res.Configuration;
import android.graphics.PixelFormat;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.util.AttributeSet;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.ViewParent;
import android.view.WindowManager;
import android.view.WindowOverlayHost;

/** Floating popup container anchored to a view or window coordinate. */
public class PopupWindow {
    public static final int INPUT_METHOD_FROM_FOCUSABLE = 0;
    public static final int INPUT_METHOD_NEEDED = 1;
    public static final int INPUT_METHOD_NOT_NEEDED = 2;

    public interface OnDismissListener {
        void onDismiss();
    }

    private Context mContext;
    private View mContentView;
    private FrameLayout mDecorView;
    private int mWidth = ViewGroup.LayoutParams.WRAP_CONTENT;
    private int mHeight = ViewGroup.LayoutParams.WRAP_CONTENT;
    private boolean mFocusable;
    private boolean mTouchable = true;
    private boolean mOutsideTouchable = false;
    private boolean mClippingEnabled = true;
    private boolean mOverlapAnchor;
    private int mInputMethodMode = INPUT_METHOD_FROM_FOCUSABLE;
    private int mSoftInputMode = WindowManager.LayoutParams.SOFT_INPUT_STATE_UNCHANGED;
    private int mWindowLayoutType = WindowManager.LayoutParams.TYPE_APPLICATION_PANEL;
    private int mAnimationStyle = -1;
    private float mElevation;
    private Drawable mBackground;
    private View.OnTouchListener mTouchInterceptor;
    private OnDismissListener mOnDismissListener;
    private boolean mIsShowing;

    public PopupWindow() {
        this(null, 0, 0);
    }

    public PopupWindow(Context context) {
        this(context, null);
    }

    public PopupWindow(Context context, AttributeSet attrs) {
        this(context, attrs, 0);
    }

    public PopupWindow(Context context, AttributeSet attrs, int defStyleAttr) {
        this(context, attrs, defStyleAttr, 0);
    }

    public PopupWindow(Context context, AttributeSet attrs, int defStyleAttr, int defStyleRes) {
        mContext = context;
    }

    public PopupWindow(View contentView) {
        this(contentView, 0, 0);
    }

    public PopupWindow(int width, int height) {
        this(null, width, height);
    }

    public PopupWindow(View contentView, int width, int height) {
        this(contentView, width, height, false);
    }

    public PopupWindow(View contentView, int width, int height, boolean focusable) {
        if (contentView != null) {
            mContext = contentView.getContext();
        }
        mContentView = contentView;
        mWidth = width;
        mHeight = height;
        mFocusable = focusable;
    }

    public Drawable getBackground() { return mBackground; }
    public void setBackgroundDrawable(Drawable background) { mBackground = background; }

    public float getElevation() { return mElevation; }
    public void setElevation(float elevation) { mElevation = elevation; }

    public int getAnimationStyle() { return mAnimationStyle; }
    public void setAnimationStyle(int animationStyle) { mAnimationStyle = animationStyle; }

    public View getContentView() { return mContentView; }
    public void setContentView(View contentView) {
        if (mIsShowing) return;
        mContentView = contentView;
        if (mContext == null && mContentView != null) {
            mContext = mContentView.getContext();
        }
    }

    public void setTouchInterceptor(View.OnTouchListener l) { mTouchInterceptor = l; }

    public boolean isFocusable() { return mFocusable; }
    public void setFocusable(boolean focusable) { mFocusable = focusable; }

    public int getInputMethodMode() { return mInputMethodMode; }
    public void setInputMethodMode(int mode) { mInputMethodMode = mode; }

    public void setSoftInputMode(int mode) { mSoftInputMode = mode; }
    public int getSoftInputMode() { return mSoftInputMode; }

    public boolean isTouchable() { return mTouchable; }
    public void setTouchable(boolean touchable) { mTouchable = touchable; }

    public boolean isOutsideTouchable() { return mOutsideTouchable; }
    public void setOutsideTouchable(boolean touchable) { mOutsideTouchable = touchable; }

    public boolean isClippingEnabled() { return mClippingEnabled; }
    public void setClippingEnabled(boolean enabled) { mClippingEnabled = enabled; }

    public void setOverlapAnchor(boolean overlapAnchor) { mOverlapAnchor = overlapAnchor; }
    public boolean getOverlapAnchor() { return mOverlapAnchor; }

    public void setWindowLayoutType(int layoutType) { mWindowLayoutType = layoutType; }
    public int getWindowLayoutType() { return mWindowLayoutType; }

    public void setWidth(int width) { mWidth = width; }
    public int getWidth() { return mWidth; }

    public void setHeight(int height) { mHeight = height; }
    public int getHeight() { return mHeight; }

    public boolean isShowing() { return mIsShowing; }

    public void setOnDismissListener(OnDismissListener onDismissListener) {
        mOnDismissListener = onDismissListener;
    }

    public int getMaxAvailableHeight(View anchor) {
        return getMaxAvailableHeight(anchor, 0, false);
    }

    public int getMaxAvailableHeight(View anchor, int yOffset) {
        return getMaxAvailableHeight(anchor, yOffset, false);
    }

    public int getMaxAvailableHeight(View anchor, int yOffset, boolean ignoreBottomDecorations) {
        if (anchor == null) return 480;
        int screenH = anchor.getResources().getDisplayMetrics().heightPixels;
        if (screenH <= 0) screenH = 1920;
        int[] loc = new int[2];
        anchor.getLocationOnScreen(loc);
        int below = screenH - (loc[1] + anchor.getHeight()) - yOffset;
        int above = loc[1] + yOffset;
        return Math.max(120, Math.max(below, above));
    }

    private WindowManager.LayoutParams createPopupLayoutParams(int gravity, int x, int y) {
        int flags = 0;
        if (!mFocusable) flags |= WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE;
        if (!mTouchable) flags |= WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE;
        if (!mFocusable && !mOutsideTouchable) {
            flags |= WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL;
        }
        int w = mWidth != 0 ? mWidth : ViewGroup.LayoutParams.WRAP_CONTENT;
        int h = mHeight != 0 ? mHeight : ViewGroup.LayoutParams.WRAP_CONTENT;
        WindowManager.LayoutParams p = new WindowManager.LayoutParams(
                w, h, mWindowLayoutType, flags, PixelFormat.TRANSLUCENT);
        p.gravity = gravity != 0 ? gravity : (Gravity.TOP | Gravity.START);
        p.x = x;
        p.y = y;
        return p;
    }

    private FrameLayout buildDecor() {
        Context ctx = mContext != null ? mContext
                : (mContentView != null ? mContentView.getContext() : null);
        FrameLayout decor = new FrameLayout(ctx) {
            @Override
            public boolean dispatchTouchEvent(MotionEvent event) {
                if (mTouchInterceptor != null && mTouchInterceptor.onTouch(this, event)) {
                    return true;
                }
                return super.dispatchTouchEvent(event);
            }
        };
        Drawable bg = mBackground;
        if (bg == null && ctx != null) {
            GradientDrawable fallback = new GradientDrawable();
            boolean night = (ctx.getResources().getConfiguration().uiMode
                    & Configuration.UI_MODE_NIGHT_MASK) == Configuration.UI_MODE_NIGHT_YES;
            fallback.setColor(night ? 0xFF303034 : 0xFFFFFFFF);
            float dp = ctx.getResources().getDisplayMetrics().density;
            if (dp <= 0f) dp = 1f;
            fallback.setCornerRadius(6f * dp);
            bg = fallback;
        }
        if (bg != null) decor.setBackground(bg);

        ViewParent oldParent = mContentView.getParent();
        if (oldParent instanceof ViewGroup) {
            ((ViewGroup) oldParent).removeView(mContentView);
        }
        int childW = mWidth == ViewGroup.LayoutParams.WRAP_CONTENT
                ? ViewGroup.LayoutParams.WRAP_CONTENT : ViewGroup.LayoutParams.MATCH_PARENT;
        int childH = mHeight == ViewGroup.LayoutParams.WRAP_CONTENT
                ? ViewGroup.LayoutParams.WRAP_CONTENT : ViewGroup.LayoutParams.MATCH_PARENT;
        decor.addView(mContentView, new FrameLayout.LayoutParams(childW, childH));
        return decor;
    }

    public void showAtLocation(View parent, int gravity, int x, int y) {
        if (mIsShowing || mContentView == null) return;
        mIsShowing = true;
        mDecorView = buildDecor();
        WindowManager.LayoutParams p = createPopupLayoutParams(gravity, x, y);
        WindowOverlayHost.addOverlay(
                mDecorView,
                p,
                new WindowOverlayHost.OnOutsideTouchListener() {
                    @Override
                    public boolean onOutsideTouch() {
                        if (mFocusable || mOutsideTouchable) {
                            dismiss();
                            return true;
                        }
                        return false;
                    }
                },
                new WindowOverlayHost.OnBackPressListener() {
                    @Override
                    public boolean onBackPress() {
                        if (mFocusable) {
                            dismiss();
                            return true;
                        }
                        return false;
                    }
                });
    }

    public void showAsDropDown(View anchor) {
        showAsDropDown(anchor, 0, 0);
    }

    public void showAsDropDown(View anchor, int xoff, int yoff) {
        showAsDropDown(anchor, xoff, yoff, Gravity.TOP | Gravity.START);
    }

    public void showAsDropDown(View anchor, int xoff, int yoff, int gravity) {
        if (mIsShowing || mContentView == null || anchor == null) return;
        int[] loc = new int[2];
        anchor.getLocationOnScreen(loc);
        int x = loc[0] + xoff;
        int y = loc[1] + (mOverlapAnchor ? 0 : anchor.getHeight()) + yoff;
        showAtLocation(anchor, Gravity.TOP | Gravity.LEFT, x, y);
    }

    public void update() {
        if (!mIsShowing || mDecorView == null) return;
        mDecorView.requestLayout();
        WindowOverlayHost.requestHostRender();
    }

    public void update(int width, int height) {
        mWidth = width;
        mHeight = height;
        if (!mIsShowing || mDecorView == null) return;
        ViewGroup.LayoutParams raw = mDecorView.getLayoutParams();
        if (raw instanceof WindowManager.LayoutParams) {
            raw.width = width;
            raw.height = height;
            WindowOverlayHost.updateOverlay(mDecorView, raw);
        }
    }

    public void update(int x, int y, int width, int height) {
        update(x, y, width, height, false);
    }

    public void update(int x, int y, int width, int height, boolean force) {
        if (width >= 0) mWidth = width;
        if (height >= 0) mHeight = height;
        if (!mIsShowing || mDecorView == null) return;
        ViewGroup.LayoutParams raw = mDecorView.getLayoutParams();
        if (raw instanceof WindowManager.LayoutParams) {
            WindowManager.LayoutParams lp = (WindowManager.LayoutParams) raw;
            lp.x = x;
            lp.y = y;
            if (width != -1 || mWidth == ViewGroup.LayoutParams.MATCH_PARENT) lp.width = mWidth;
            if (height != -1 || mHeight == ViewGroup.LayoutParams.MATCH_PARENT) lp.height = mHeight;
            WindowOverlayHost.updateOverlay(mDecorView, lp);
        }
    }

    public void update(View anchor, int width, int height) {
        update(anchor, 0, 0, width, height);
    }

    public void update(View anchor, int xoff, int yoff, int width, int height) {
        if (anchor == null) return;
        int[] loc = new int[2];
        anchor.getLocationOnScreen(loc);
        update(loc[0] + xoff, loc[1] + (mOverlapAnchor ? 0 : anchor.getHeight()) + yoff, width, height);
    }

    public void dismiss() {
        if (!mIsShowing) return;
        mIsShowing = false;
        FrameLayout decor = mDecorView;
        mDecorView = null;
        if (decor != null) {
            WindowOverlayHost.removeOverlay(decor);
            decor.removeAllViews();
        }
        if (mOnDismissListener != null) {
            mOnDismissListener.onDismiss();
        }
    }
}
