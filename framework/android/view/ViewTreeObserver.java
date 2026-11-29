package android.view;

import java.util.ArrayList;

/** Dispatches view-tree lifecycle notifications to registered listeners. */
public final class ViewTreeObserver {
    public interface OnGlobalLayoutListener { void onGlobalLayout(); }
    public interface OnPreDrawListener { boolean onPreDraw(); }
    public interface OnScrollChangedListener { void onScrollChanged(); }
    public interface OnTouchModeChangeListener { void onTouchModeChanged(boolean isInTouchMode); }
    public interface OnDrawListener { void onDraw(); }
    public interface OnWindowFocusChangeListener { void onWindowFocusChanged(boolean hasFocus); }
    public interface OnGlobalFocusChangeListener { void onGlobalFocusChanged(View oldFocus, View newFocus); }
    public interface OnWindowAttachListener {
        void onWindowAttached();
        void onWindowDetached();
    }

    private final ArrayList<OnDrawListener> mDrawListeners = new ArrayList<OnDrawListener>();
    private final ArrayList<OnGlobalLayoutListener> mGlobalLayoutListeners = new ArrayList<OnGlobalLayoutListener>();
    private final ArrayList<OnPreDrawListener> mPreDrawListeners = new ArrayList<OnPreDrawListener>();
    private final ArrayList<OnScrollChangedListener> mScrollChangedListeners = new ArrayList<OnScrollChangedListener>();
    private final ArrayList<OnTouchModeChangeListener> mTouchModeListeners = new ArrayList<OnTouchModeChangeListener>();
    private final ArrayList<OnWindowFocusChangeListener> mWindowFocusListeners = new ArrayList<OnWindowFocusChangeListener>();
    private final ArrayList<OnGlobalFocusChangeListener> mGlobalFocusListeners = new ArrayList<OnGlobalFocusChangeListener>();
    private final ArrayList<OnWindowAttachListener> mWindowAttachListeners = new ArrayList<OnWindowAttachListener>();
    private boolean mDispatchingDraw;

    public void addOnDrawListener(OnDrawListener listener) {
        if (listener == null) throw new NullPointerException();
        if (mDispatchingDraw) throw new IllegalStateException("Cannot add a draw listener during drawing");
        mDrawListeners.add(listener);
    }

    public void removeOnDrawListener(OnDrawListener listener) {
        if (mDispatchingDraw) throw new IllegalStateException("Cannot remove a draw listener during drawing");
        mDrawListeners.remove(listener);
    }

    public void dispatchOnDraw() {
        mDispatchingDraw = true;
        try {
            ArrayList<OnDrawListener> copy = new ArrayList<OnDrawListener>(mDrawListeners);
            for (int i = 0; i < copy.size(); i++) copy.get(i).onDraw();
        } finally {
            mDispatchingDraw = false;
        }
    }

    public void addOnGlobalLayoutListener(OnGlobalLayoutListener listener) {
        if (listener != null) mGlobalLayoutListeners.add(listener);
    }

    public void removeOnGlobalLayoutListener(OnGlobalLayoutListener victim) {
        mGlobalLayoutListeners.remove(victim);
    }

    public void removeGlobalOnLayoutListener(OnGlobalLayoutListener victim) {
        removeOnGlobalLayoutListener(victim);
    }

    public void dispatchOnGlobalLayout() {
        if (mGlobalLayoutListeners.isEmpty()) return;
        ArrayList<OnGlobalLayoutListener> copy = new ArrayList<OnGlobalLayoutListener>(mGlobalLayoutListeners);
        for (int i = 0; i < copy.size(); i++) copy.get(i).onGlobalLayout();
    }

    public void addOnPreDrawListener(OnPreDrawListener listener) {
        if (listener != null) mPreDrawListeners.add(listener);
    }

    public void removeOnPreDrawListener(OnPreDrawListener victim) {
        mPreDrawListeners.remove(victim);
    }

    public boolean dispatchOnPreDraw() {
        if (mPreDrawListeners.isEmpty()) return false;
        boolean cancelDraw = false;
        ArrayList<OnPreDrawListener> copy = new ArrayList<OnPreDrawListener>(mPreDrawListeners);
        for (int i = 0; i < copy.size(); i++) {
            cancelDraw |= !copy.get(i).onPreDraw();
        }
        return cancelDraw;
    }

    public void addOnScrollChangedListener(OnScrollChangedListener listener) {
        if (listener != null) mScrollChangedListeners.add(listener);
    }

    public void removeOnScrollChangedListener(OnScrollChangedListener victim) {
        mScrollChangedListeners.remove(victim);
    }

    public void dispatchOnScrollChanged() {
        if (mScrollChangedListeners.isEmpty()) return;
        ArrayList<OnScrollChangedListener> copy = new ArrayList<OnScrollChangedListener>(mScrollChangedListeners);
        for (int i = 0; i < copy.size(); i++) copy.get(i).onScrollChanged();
    }

    public void addOnTouchModeChangeListener(OnTouchModeChangeListener listener) {
        if (listener != null) mTouchModeListeners.add(listener);
    }

    public void removeOnTouchModeChangeListener(OnTouchModeChangeListener victim) {
        mTouchModeListeners.remove(victim);
    }

    public void dispatchOnTouchModeChanged(boolean inTouchMode) {
        if (mTouchModeListeners.isEmpty()) return;
        ArrayList<OnTouchModeChangeListener> copy = new ArrayList<OnTouchModeChangeListener>(mTouchModeListeners);
        for (int i = 0; i < copy.size(); i++) copy.get(i).onTouchModeChanged(inTouchMode);
    }

    public void addOnWindowFocusChangeListener(OnWindowFocusChangeListener listener) {
        if (listener != null) mWindowFocusListeners.add(listener);
    }

    public void removeOnWindowFocusChangeListener(OnWindowFocusChangeListener victim) {
        mWindowFocusListeners.remove(victim);
    }

    public void dispatchOnWindowFocusChange(boolean hasFocus) {
        if (mWindowFocusListeners.isEmpty()) return;
        ArrayList<OnWindowFocusChangeListener> copy = new ArrayList<OnWindowFocusChangeListener>(mWindowFocusListeners);
        for (int i = 0; i < copy.size(); i++) copy.get(i).onWindowFocusChanged(hasFocus);
    }

    public void addOnGlobalFocusChangeListener(OnGlobalFocusChangeListener listener) {
        if (listener != null) mGlobalFocusListeners.add(listener);
    }

    public void removeOnGlobalFocusChangeListener(OnGlobalFocusChangeListener victim) {
        mGlobalFocusListeners.remove(victim);
    }

    public void dispatchOnGlobalFocusChange(View oldFocus, View newFocus) {
        if (mGlobalFocusListeners.isEmpty()) return;
        ArrayList<OnGlobalFocusChangeListener> copy = new ArrayList<OnGlobalFocusChangeListener>(mGlobalFocusListeners);
        for (int i = 0; i < copy.size(); i++) copy.get(i).onGlobalFocusChanged(oldFocus, newFocus);
    }

    public void addOnWindowAttachListener(OnWindowAttachListener listener) {
        if (listener != null) mWindowAttachListeners.add(listener);
    }

    public void removeOnWindowAttachListener(OnWindowAttachListener victim) {
        mWindowAttachListeners.remove(victim);
    }

    public boolean isAlive() { return true; }
}
