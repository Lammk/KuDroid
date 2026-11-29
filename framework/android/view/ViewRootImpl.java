package android.view;

import android.graphics.Rect;

/** Root view coordinator exposing attach metadata for framework and compat inset queries. */
public final class ViewRootImpl implements ViewParent {
    final View.AttachInfo mAttachInfo;
    private final View mRoot;

    ViewRootImpl(View root) {
        mRoot = root;
        mAttachInfo = new View.AttachInfo(this);
    }

    void syncVisibleInsets(View view) {
        if (view == null) return;
        WindowInsets insets = view.getRootWindowInsets();
        if (insets != null) {
            int l = insets.getSystemWindowInsetLeft();
            int t = insets.getSystemWindowInsetTop();
            int r = insets.getSystemWindowInsetRight();
            int b = insets.getSystemWindowInsetBottom();
            mAttachInfo.mVisibleInsets.set(l, t, r, b);
            mAttachInfo.mContentInsets.set(l, t, r, b);
            mAttachInfo.mStableInsets.set(
                    insets.getStableInsetLeft(),
                    insets.getStableInsetTop(),
                    insets.getStableInsetRight(),
                    insets.getStableInsetBottom());
        }
    }

    public View getView() { return mRoot; }

    @Override
    public ViewParent getParent() { return null; }

    @Override
    public void requestLayout() {
        if (mRoot != null) mRoot.requestLayout();
    }

    @Override
    public boolean isLayoutRequested() {
        return mRoot != null && mRoot.isLayoutRequested();
    }

    @Override
    public void invalidateChild(View child, Rect r) {
        if (mRoot != null) mRoot.invalidate();
    }

    public ViewParent invalidateChildInParent(int[] location, Rect r) {
        if (mRoot != null) mRoot.invalidate();
        return null;
    }

    @Override
    public void requestDisallowInterceptTouchEvent(boolean disallowIntercept) {}

    @Override
    public void requestChildFocus(View child, View focused) {}

    @Override
    public void clearChildFocus(View child) {}

    @Override
    public View focusSearch(View v, int direction) { return null; }

    @Override
    public boolean requestChildRectangleOnScreen(View child, Rect rectangle, boolean immediate) {
        return false;
    }

    @Override
    public void childHasTransientStateChanged(View child, boolean hasTransientState) {}

    @Override
    public void bringChildToFront(View child) {}

    @Override
    public boolean showContextMenuForChild(View originalView) { return false; }

    public boolean showContextMenuForChild(View originalView, float x, float y) { return false; }

    public ActionMode startActionModeForChild(View originalView, ActionMode.Callback callback) {
        return null;
    }

    @Override
    public ActionMode startActionModeForChild(View originalView, ActionMode.Callback callback, int type) {
        return null;
    }

    @Override
    public void childDrawableStateChanged(View child) {}

    @Override
    public void requestTransparentRegion(View child) {}

    @Override
    public void recomputeViewAttributes(View child) {}

    @Override
    public boolean getChildVisibleRect(View child, Rect r, android.graphics.Point offset) {
        return false;
    }

    public boolean requestSendAccessibilityEvent(View child,
            android.view.accessibility.AccessibilityEvent event) {
        return false;
    }

    @Override
    public void notifySubtreeAccessibilityStateChanged(View child, View source, int changeType) {}

    public boolean canResolveLayoutDirection() { return true; }

    public boolean isLayoutDirectionResolved() { return true; }

    public int getLayoutDirection() { return View.LAYOUT_DIRECTION_LTR; }

    public boolean canResolveTextDirection() { return true; }

    public boolean isTextDirectionResolved() { return true; }

    public int getTextDirection() { return View.TEXT_DIRECTION_INHERIT; }

    public boolean canResolveTextAlignment() { return true; }

    public boolean isTextAlignmentResolved() { return true; }

    public int getTextAlignment() { return View.TEXT_ALIGNMENT_INHERIT; }

    public void createContextMenu(ContextMenu menu) {}

    @Override
    public boolean onStartNestedScroll(View child, View target, int nestedScrollAxes) { return false; }

    @Override
    public void onNestedScrollAccepted(View child, View target, int nestedScrollAxes) {}

    @Override
    public void onStopNestedScroll(View target) {}

    @Override
    public void onNestedScroll(View target, int dxConsumed, int dyConsumed,
            int dxUnconsumed, int dyUnconsumed) {}

    @Override
    public void onNestedPreScroll(View target, int dx, int dy, int[] consumed) {}

    @Override
    public boolean onNestedFling(View target, float velocityX, float velocityY, boolean consumed) {
        return false;
    }

    @Override
    public boolean onNestedPreFling(View target, float velocityX, float velocityY) { return false; }

    @Override
    public boolean onNestedPrePerformAccessibilityAction(View target, int action, android.os.Bundle arguments) {
        return false;
    }

    public int getNestedScrollAxes() { return 0; }
}
