package android.view;

public class WindowManagerImpl implements WindowManager {
    public WindowManagerImpl() {}

    @Override
    public Display getDefaultDisplay() {
        return new Display();
    }

    @Override
    public void addView(View view, ViewGroup.LayoutParams params) {
        WindowOverlayHost.addOverlay(view, params, null, null);
    }

    @Override
    public void updateViewLayout(View view, ViewGroup.LayoutParams params) {
        WindowOverlayHost.updateOverlay(view, params);
    }

    @Override
    public void removeView(View view) {
        WindowOverlayHost.removeOverlay(view);
    }

    @Override
    public void removeViewImmediate(View view) {
        WindowOverlayHost.removeOverlay(view);
    }
}
