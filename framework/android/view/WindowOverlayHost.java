package android.view;

import android.app.Activity;
import android.app.ActivityThread;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Rect;
import java.util.ArrayList;

/** Manages floating overlay windows (dialogs, popups, and WindowManager panels) above the Activity decor. */
public final class WindowOverlayHost {
    public interface OnOutsideTouchListener {
        boolean onOutsideTouch();
    }

    public interface OnBackPressListener {
        boolean onBackPress();
    }

    private static final class Entry {
        final View view;
        WindowManager.LayoutParams params;
        OnOutsideTouchListener outsideListener;
        OnBackPressListener backListener;
        int left;
        int top;
        int right;
        int bottom;

        Entry(View view, WindowManager.LayoutParams params,
                OnOutsideTouchListener outside, OnBackPressListener back) {
            this.view = view;
            this.params = params;
            this.outsideListener = outside;
            this.backListener = back;
        }
    }

    private static final ArrayList<Entry> sOverlays = new ArrayList<Entry>();
    private static Entry sTouchOwner;
    private static final Paint sDimPaint = new Paint();

    private WindowOverlayHost() {}

    private static WindowManager.LayoutParams normalizeParams(ViewGroup.LayoutParams raw) {
        if (raw instanceof WindowManager.LayoutParams) {
            return (WindowManager.LayoutParams) raw;
        }
        WindowManager.LayoutParams out = new WindowManager.LayoutParams(
                raw != null ? raw.width : ViewGroup.LayoutParams.WRAP_CONTENT,
                raw != null ? raw.height : ViewGroup.LayoutParams.WRAP_CONTENT,
                WindowManager.LayoutParams.TYPE_APPLICATION_PANEL,
                0,
                android.graphics.PixelFormat.TRANSLUCENT);
        out.gravity = Gravity.CENTER;
        return out;
    }

    public static void addOverlay(View view, ViewGroup.LayoutParams rawParams,
            OnOutsideTouchListener outsideListener, OnBackPressListener backListener) {
        if (view == null) return;
        WindowManager.LayoutParams params = normalizeParams(rawParams);
        boolean newlyAdded = false;
        synchronized (sOverlays) {
            for (int i = 0; i < sOverlays.size(); i++) {
                Entry existing = sOverlays.get(i);
                if (existing.view == view) {
                    existing.params = params;
                    existing.outsideListener = outsideListener;
                    existing.backListener = backListener;
                    view.setLayoutParamsNoRequest(params);
                    requestHostRender();
                    return;
                }
            }
            sOverlays.add(new Entry(view, params, outsideListener, backListener));
            newlyAdded = true;
        }
        view.setLayoutParamsNoRequest(params);
        if (newlyAdded && !view.isAttachedToWindow()) {
            view.dispatchAttachedToWindow();
        }
        view.requestLayout();
        requestHostRender();
    }

    public static void updateOverlay(View view, ViewGroup.LayoutParams rawParams) {
        if (view == null) return;
        WindowManager.LayoutParams params = normalizeParams(rawParams);
        synchronized (sOverlays) {
            for (int i = 0; i < sOverlays.size(); i++) {
                Entry existing = sOverlays.get(i);
                if (existing.view == view) {
                    existing.params = params;
                    view.setLayoutParamsNoRequest(params);
                    view.requestLayout();
                    break;
                }
            }
        }
        requestHostRender();
    }

    public static void removeOverlay(View view) {
        if (view == null) return;
        boolean removed = false;
        synchronized (sOverlays) {
            for (int i = sOverlays.size() - 1; i >= 0; i--) {
                if (sOverlays.get(i).view == view) {
                    if (sTouchOwner == sOverlays.get(i)) sTouchOwner = null;
                    sOverlays.remove(i);
                    removed = true;
                }
            }
        }
        if (removed) {
            if (view.isAttachedToWindow()) {
                view.dispatchDetachedFromWindow();
            }
            requestHostRender();
        }
    }

    public static boolean hasVisibleOverlays() {
        synchronized (sOverlays) {
            for (int i = 0; i < sOverlays.size(); i++) {
                if (sOverlays.get(i).view.getVisibility() == View.VISIBLE) return true;
            }
            return false;
        }
    }

    public static void measureAndLayout(int screenWidth, int screenHeight) {
        if (screenWidth <= 0 || screenHeight <= 0) return;
        Entry[] snapshot;
        synchronized (sOverlays) {
            if (sOverlays.isEmpty()) return;
            snapshot = sOverlays.toArray(new Entry[sOverlays.size()]);
        }
        for (int i = 0; i < snapshot.length; i++) {
            Entry e = snapshot[i];
            if (e.view.getVisibility() != View.VISIBLE) continue;
            WindowManager.LayoutParams lp = e.params;
            int wSpec;
            if (lp.width >= 0) {
                wSpec = View.MeasureSpec.makeMeasureSpec(Math.min(screenWidth, lp.width), View.MeasureSpec.EXACTLY);
            } else if (lp.width == ViewGroup.LayoutParams.MATCH_PARENT) {
                wSpec = View.MeasureSpec.makeMeasureSpec(screenWidth, View.MeasureSpec.EXACTLY);
            } else {
                wSpec = View.MeasureSpec.makeMeasureSpec(screenWidth, View.MeasureSpec.AT_MOST);
            }

            int hSpec;
            if (lp.height >= 0) {
                hSpec = View.MeasureSpec.makeMeasureSpec(Math.min(screenHeight, lp.height), View.MeasureSpec.EXACTLY);
            } else if (lp.height == ViewGroup.LayoutParams.MATCH_PARENT) {
                hSpec = View.MeasureSpec.makeMeasureSpec(screenHeight, View.MeasureSpec.EXACTLY);
            } else {
                hSpec = View.MeasureSpec.makeMeasureSpec(screenHeight, View.MeasureSpec.AT_MOST);
            }

            e.view.measure(wSpec, hSpec);
            int w = Math.max(0, Math.min(screenWidth, e.view.getMeasuredWidth()));
            int h = Math.max(0, Math.min(screenHeight, e.view.getMeasuredHeight()));

            Rect container = new Rect(0, 0, screenWidth, screenHeight);
            Rect out = new Rect();
            int grav = lp.gravity != 0 ? lp.gravity : Gravity.CENTER;
            Gravity.apply(grav, w, h, container, lp.x, lp.y, out);

            int left = Math.max(0, Math.min(screenWidth - w, out.left));
            int top = Math.max(0, Math.min(screenHeight - h, out.top));
            e.left = left;
            e.top = top;
            e.right = left + w;
            e.bottom = top + h;
            e.view.layout(0, 0, w, h);
        }
    }

    public static void drawOverlays(Canvas canvas, int screenWidth, int screenHeight) {
        if (canvas == null) return;
        Entry[] snapshot;
        synchronized (sOverlays) {
            if (sOverlays.isEmpty()) return;
            snapshot = sOverlays.toArray(new Entry[sOverlays.size()]);
        }
        for (int i = 0; i < snapshot.length; i++) {
            Entry e = snapshot[i];
            if (e.view.getVisibility() != View.VISIBLE) continue;
            WindowManager.LayoutParams lp = e.params;
            if ((lp.flags & WindowManager.LayoutParams.FLAG_DIM_BEHIND) != 0 && lp.dimAmount > 0f) {
                int dimAlpha = Math.max(0, Math.min(220, Math.round(lp.dimAmount * 150f)));
                if (dimAlpha > 0) {
                    sDimPaint.setStyle(Paint.Style.FILL);
                    sDimPaint.setColor(dimAlpha << 24);
                    canvas.drawRect(0, 0, screenWidth, screenHeight, sDimPaint);
                }
            }
            int save = canvas.save();
            try {
                canvas.translate(e.left, e.top);
                canvas.clipRect(0, 0, e.right - e.left, e.bottom - e.top);
                e.view.draw(canvas);
            } finally {
                canvas.restoreToCount(save);
            }
        }
    }

    public static boolean dispatchTouchEvent(MotionEvent event) {
        if (event == null) return false;
        Entry[] snapshot;
        synchronized (sOverlays) {
            if (sOverlays.isEmpty()) return false;
            snapshot = sOverlays.toArray(new Entry[sOverlays.size()]);
        }
        int action = event.getActionMasked();
        if (action != MotionEvent.ACTION_DOWN && sTouchOwner != null) {
            Entry owner = sTouchOwner;
            if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL) {
                sTouchOwner = null;
            }
            MotionEvent copy = MotionEvent.obtain(event);
            try {
                copy.offsetLocation(-owner.left, -owner.top);
                owner.view.dispatchTouchEvent(copy);
                requestHostRender();
                return true;
            } finally {
                copy.recycle();
            }
        }

        float x = event.getX();
        float y = event.getY();
        for (int i = snapshot.length - 1; i >= 0; i--) {
            Entry e = snapshot[i];
            if (e.view.getVisibility() != View.VISIBLE) continue;
            WindowManager.LayoutParams lp = e.params;
            if ((lp.flags & WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE) != 0) continue;

            boolean inside = x >= e.left && x < e.right && y >= e.top && y < e.bottom;
            if (inside) {
                MotionEvent copy = MotionEvent.obtain(event);
                boolean handled;
                try {
                    copy.offsetLocation(-e.left, -e.top);
                    handled = e.view.dispatchTouchEvent(copy);
                } finally {
                    copy.recycle();
                }
                boolean modal = (lp.flags & WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL) == 0;
                if (handled || modal) {
                    if (action == MotionEvent.ACTION_DOWN) sTouchOwner = e;
                    requestHostRender();
                    return true;
                }
            } else {
                if (action == MotionEvent.ACTION_DOWN && e.outsideListener != null) {
                    if (e.outsideListener.onOutsideTouch()) {
                        requestHostRender();
                        return true;
                    }
                }
                if ((lp.flags & WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL) == 0) {
                    return true;
                }
            }
        }
        return false;
    }

    public static boolean dispatchBackPressed() {
        Entry[] snapshot;
        synchronized (sOverlays) {
            if (sOverlays.isEmpty()) return false;
            snapshot = sOverlays.toArray(new Entry[sOverlays.size()]);
        }
        for (int i = snapshot.length - 1; i >= 0; i--) {
            Entry e = snapshot[i];
            if (e.view.getVisibility() == View.VISIBLE && e.backListener != null) {
                if (e.backListener.onBackPress()) {
                    requestHostRender();
                    return true;
                }
            }
        }
        return false;
    }

    public static View findFocus() {
        Entry[] snapshot;
        synchronized (sOverlays) {
            if (sOverlays.isEmpty()) return null;
            snapshot = sOverlays.toArray(new Entry[sOverlays.size()]);
        }
        for (int i = snapshot.length - 1; i >= 0; i--) {
            Entry e = snapshot[i];
            if (e.view.getVisibility() != View.VISIBLE) continue;
            if ((e.params.flags & WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE) != 0) continue;
            View focused = findFocusIn(e.view);
            if (focused != null) return focused;
        }
        return null;
    }

    private static View findFocusIn(View v) {
        if (v == null) return null;
        if (v.isFocused()) return v;
        if (v instanceof ViewGroup) {
            ViewGroup g = (ViewGroup) v;
            for (int i = 0; i < g.getChildCount(); i++) {
                View found = findFocusIn(g.getChildAt(i));
                if (found != null) return found;
            }
        }
        return null;
    }

    public static void clearAll() {
        synchronized (sOverlays) {
            sOverlays.clear();
            sTouchOwner = null;
        }
    }

    public static void requestHostRender() {
        Activity act = ActivityThread.currentActivity();
        if (act != null) {
            act.requestRender();
        }
    }
}
