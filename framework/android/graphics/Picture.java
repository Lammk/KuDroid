package android.graphics;

import java.util.ArrayList;

public class Picture {
    private int mWidth;
    private int mHeight;
    private RecordingCanvas mRecording;
    private ArrayList<RecordingCanvas.DrawOp> mOps;

    public Picture() {}

    public Canvas beginRecording(int width, int height) {
        if (mRecording != null) {
            throw new IllegalStateException("Picture already recording");
        }
        mWidth = Math.max(0, width);
        mHeight = Math.max(0, height);
        mRecording = new RecordingCanvas(mWidth, mHeight);
        return mRecording;
    }

    public void endRecording() {
        if (mRecording == null) return;
        mOps = mRecording.finishRecording();
        mRecording = null;
    }

    public int getWidth() { return mWidth; }

    public int getHeight() { return mHeight; }

    public void draw(Canvas canvas) {
        if (canvas == null || mOps == null) return;
        for (int i = 0, n = mOps.size(); i < n; i++) {
            mOps.get(i).apply(canvas);
        }
    }
}
