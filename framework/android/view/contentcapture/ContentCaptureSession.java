package android.view.contentcapture;

import android.graphics.Insets;
import android.view.ViewStructure;
import android.view.autofill.AutofillId;
import java.util.List;

/** Content capture session API for virtual and view hierarchy notifications. */
public class ContentCaptureSession implements AutoCloseable {
    private final int mId;

    public ContentCaptureSession() {
        mId = 0;
    }

    public ContentCaptureSession(int id) {
        mId = id;
    }

    public AutofillId newAutofillId(AutofillId hostId, long virtualChildId) {
        if (hostId == null) throw new NullPointerException("hostId == null");
        return new AutofillId(hostId, virtualChildId, mId);
    }

    public ViewStructure newVirtualViewStructure(AutofillId parentId, long virtualId) {
        ViewStructure structure = new ViewStructure();
        if (parentId != null) {
            structure.setAutofillId(parentId, (int) virtualId);
        }
        return structure;
    }

    public void notifyViewAppeared(ViewStructure node) {}
    public void notifyViewsAppeared(List<ViewStructure> appearedNodes) {}
    public void notifyViewDisappeared(AutofillId id) {}
    public void notifyViewsDisappeared(AutofillId hostId, long[] virtualIds) {}
    public void notifyViewTextChanged(AutofillId id, CharSequence text) {}
    public void notifyViewInsetsChanged(Insets viewInsets) {}
    public void flush() {}
    public void destroy() {}

    @Override
    public void close() {
        destroy();
    }
}
