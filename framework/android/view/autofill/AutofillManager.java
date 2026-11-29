package android.view.autofill;

import android.content.ComponentName;
import android.graphics.Rect;
import android.view.View;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.atomic.AtomicInteger;

/** Autofill system service (absent-service semantics when no provider is active). */
public final class AutofillManager {
    public static final String EXTRA_ASSIST_STRUCTURE = "android.view.autofill.extra.ASSIST_STRUCTURE";
    public static final String EXTRA_AUTHENTICATION_RESULT = "android.view.autofill.extra.AUTHENTICATION_RESULT";
    public static final String EXTRA_CLIENT_STATE = "android.view.autofill.extra.CLIENT_STATE";
    public static final String EXTRA_RESTORE_SESSION_TOKEN = "android.view.autofill.extra.RESTORE_SESSION_TOKEN";
    public static final int FLAG_ADD_CLIENT_ENABLED = 0x1;
    public static final int NO_SESSION = Integer.MAX_VALUE;

    private static final AtomicInteger sNextId = new AtomicInteger(100000);
    private final List<AutofillCallback> mCallbacks = new ArrayList<AutofillCallback>();

    public AutofillManager() {}

    public boolean isEnabled() { return false; }
    public boolean isAutofillSupported() { return false; }
    public boolean hasEnabledAutofillServices() { return false; }
    public ComponentName getAutofillServiceComponentName() { return null; }

    public AutofillId getNextAutofillId() {
        return new AutofillId(sNextId.incrementAndGet());
    }

    public void commit() {}
    public void cancel() {}
    public void disableAutofillServices() {}

    public void notifyViewEntered(View view) {}
    public void notifyViewEntered(View view, int virtualId, Rect absBounds) {}
    public void notifyViewExited(View view) {}
    public void notifyViewExited(View view, int virtualId) {}
    public void notifyViewVisibilityChanged(View view, boolean isVisible) {}
    public void notifyViewVisibilityChanged(View view, int virtualId, boolean isVisible) {}
    public void notifyValueChanged(View view) {}
    public void notifyValueChanged(View view, int virtualId, AutofillValue value) {}
    public void notifyViewClicked(View view) {}
    public void notifyViewClicked(View view, int virtualId) {}
    public void requestAutofill(View view) {}
    public void requestAutofill(View view, int virtualId, Rect absBounds) {}

    public void registerCallback(AutofillCallback callback) {
        if (callback == null) return;
        synchronized (mCallbacks) {
            if (!mCallbacks.contains(callback)) {
                mCallbacks.add(callback);
            }
        }
    }

    public void unregisterCallback(AutofillCallback callback) {
        if (callback == null) return;
        synchronized (mCallbacks) {
            mCallbacks.remove(callback);
        }
    }

    public abstract static class AutofillCallback {
        public static final int EVENT_INPUT_SHOWN = 1;
        public static final int EVENT_INPUT_HIDDEN = 2;
        public static final int EVENT_INPUT_UNAVAILABLE = 3;

        public void onAutofillEvent(View view, int event) {}
        public void onAutofillEvent(View view, int virtualId, int event) {}
    }
}
