package android.view.accessibility;

import android.accessibilityservice.AccessibilityServiceInfo;
import android.content.Context;
import android.os.Handler;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.concurrent.Executor;

/** System accessibility manager (absent-service semantics when no accessibility service runs). */
public final class AccessibilityManager {
    public static final int FLAG_CONTENT_ICONS = 1;
    public static final int FLAG_CONTENT_TEXT = 2;
    public static final int FLAG_CONTENT_CONTROLS = 4;

    public interface AccessibilityStateChangeListener {
        void onAccessibilityStateChanged(boolean enabled);
    }

    public interface TouchExplorationStateChangeListener {
        void onTouchExplorationStateChanged(boolean enabled);
    }

    public interface AccessibilityServicesStateChangeListener {
        void onAccessibilityServicesStateChanged(AccessibilityManager manager);
    }

    public interface HighTextContrastChangeListener {
        void onHighTextContrastStateChanged(boolean enabled);
    }

    private static AccessibilityManager sInstance;

    private final List<AccessibilityStateChangeListener> mStateListeners =
            new ArrayList<AccessibilityStateChangeListener>();
    private final List<TouchExplorationStateChangeListener> mTouchExplorationListeners =
            new ArrayList<TouchExplorationStateChangeListener>();
    private final List<AccessibilityServicesStateChangeListener> mServicesStateListeners =
            new ArrayList<AccessibilityServicesStateChangeListener>();

    public AccessibilityManager() {}

    public static synchronized AccessibilityManager getInstance(Context context) {
        if (sInstance == null) {
            sInstance = new AccessibilityManager();
        }
        return sInstance;
    }

    public boolean isEnabled() { return false; }
    public boolean isTouchExplorationEnabled() { return false; }
    public boolean isHighTextContrastEnabled() { return false; }

    public int getRecommendedTimeoutMillis(int originalTimeout, int uiContentFlags) {
        return originalTimeout;
    }

    public void sendAccessibilityEvent(AccessibilityEvent event) {}
    public void interrupt() {}

    public List<AccessibilityServiceInfo> getInstalledAccessibilityServiceList() {
        return Collections.emptyList();
    }

    public List<AccessibilityServiceInfo> getEnabledAccessibilityServiceList(int feedbackTypeFlags) {
        return Collections.emptyList();
    }

    public boolean addAccessibilityStateChangeListener(AccessibilityStateChangeListener listener) {
        if (listener == null) return false;
        synchronized (mStateListeners) {
            if (!mStateListeners.contains(listener)) mStateListeners.add(listener);
        }
        return true;
    }

    public void addAccessibilityStateChangeListener(
            AccessibilityStateChangeListener listener, Handler handler) {
        addAccessibilityStateChangeListener(listener);
    }

    public boolean removeAccessibilityStateChangeListener(AccessibilityStateChangeListener listener) {
        synchronized (mStateListeners) {
            return mStateListeners.remove(listener);
        }
    }

    public boolean addTouchExplorationStateChangeListener(TouchExplorationStateChangeListener listener) {
        if (listener == null) return false;
        synchronized (mTouchExplorationListeners) {
            if (!mTouchExplorationListeners.contains(listener)) mTouchExplorationListeners.add(listener);
        }
        return true;
    }

    public void addTouchExplorationStateChangeListener(
            TouchExplorationStateChangeListener listener, Handler handler) {
        addTouchExplorationStateChangeListener(listener);
    }

    public boolean removeTouchExplorationStateChangeListener(TouchExplorationStateChangeListener listener) {
        synchronized (mTouchExplorationListeners) {
            return mTouchExplorationListeners.remove(listener);
        }
    }

    public void addAccessibilityServicesStateChangeListener(
            AccessibilityServicesStateChangeListener listener, Handler handler) {
        if (listener == null) return;
        synchronized (mServicesStateListeners) {
            if (!mServicesStateListeners.contains(listener)) mServicesStateListeners.add(listener);
        }
    }

    public void addAccessibilityServicesStateChangeListener(
            Executor executor, AccessibilityServicesStateChangeListener listener) {
        addAccessibilityServicesStateChangeListener(listener, null);
    }

    public boolean removeAccessibilityServicesStateChangeListener(
            AccessibilityServicesStateChangeListener listener) {
        synchronized (mServicesStateListeners) {
            return mServicesStateListeners.remove(listener);
        }
    }
}
