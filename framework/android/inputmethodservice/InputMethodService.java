package android.inputmethodservice;

import android.app.Service;
import android.content.Intent;
import android.os.IBinder;
import android.view.View;

public class InputMethodService extends Service {

    public InputMethodService() {
    }

    @Override
    public IBinder onBind(Intent intent) {
        return null;
    }

    public View onCreateInputView() {
        return null;
    }

    public View onCreateCandidatesView() {
        return null;
    }

    public boolean onEvaluateFullscreenMode() {
        return false;
    }

    public void requestHideSelf(int flags) {
    }
}
