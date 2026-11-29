package android.graphics;

import java.util.ArrayList;

/**
 * Canvas recording draw operations into an in-memory display list for RenderNode/Picture.
 */
public class RecordingCanvas extends Canvas {

    interface DrawOp {
        void apply(Canvas target);
    }

    private final ArrayList<DrawOp> mOps = new ArrayList<DrawOp>();
    private int mLocalSaveCount = 1;

    RecordingCanvas(int width, int height) {
        super(true);
        setRecordingExtent(width, height);
    }

    ArrayList<DrawOp> finishRecording() {
        return new ArrayList<DrawOp>(mOps);
    }

    @Override
    public boolean isHardwareAccelerated() {
        return true;
    }

    @Override
    public int getSaveCount() {
        return mLocalSaveCount;
    }

    @Override
    public int save() {
        final int prev = mLocalSaveCount++;
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.save(); }
        });
        return prev;
    }

    @Override
    public int save(final int saveFlags) {
        final int prev = mLocalSaveCount++;
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.save(saveFlags); }
        });
        return prev;
    }

    @Override
    public int saveLayer(RectF bounds, Paint paint) {
        return saveLayer(bounds, paint, ALL_SAVE_FLAG);
    }

    @Override
    public int saveLayer(RectF bounds, Paint paint, final int saveFlags) {
        final int prev = mLocalSaveCount++;
        final RectF boundsCopy = bounds != null ? new RectF(bounds) : null;
        final Paint paintCopy = paint != null ? new Paint(paint) : null;
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) {
                target.saveLayer(boundsCopy, paintCopy, saveFlags);
            }
        });
        return prev;
    }

    @Override
    public int saveLayer(final float left, final float top, final float right, final float bottom, Paint paint) {
        return saveLayer(left, top, right, bottom, paint, ALL_SAVE_FLAG);
    }

    @Override
    public int saveLayer(final float left, final float top, final float right, final float bottom, Paint paint, final int saveFlags) {
        final int prev = mLocalSaveCount++;
        final Paint paintCopy = paint != null ? new Paint(paint) : null;
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) {
                target.saveLayer(left, top, right, bottom, paintCopy, saveFlags);
            }
        });
        return prev;
    }

    @Override
    public int saveLayerAlpha(RectF bounds, final int alpha) {
        return saveLayerAlpha(bounds, alpha, ALL_SAVE_FLAG);
    }

    @Override
    public int saveLayerAlpha(RectF bounds, final int alpha, final int saveFlags) {
        final int prev = mLocalSaveCount++;
        final RectF boundsCopy = bounds != null ? new RectF(bounds) : null;
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) {
                target.saveLayerAlpha(boundsCopy, alpha, saveFlags);
            }
        });
        return prev;
    }

    @Override
    public int saveLayerAlpha(final float left, final float top, final float right, final float bottom, final int alpha) {
        return saveLayerAlpha(left, top, right, bottom, alpha, ALL_SAVE_FLAG);
    }

    @Override
    public int saveLayerAlpha(final float left, final float top, final float right, final float bottom, final int alpha, final int saveFlags) {
        final int prev = mLocalSaveCount++;
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) {
                target.saveLayerAlpha(left, top, right, bottom, alpha, saveFlags);
            }
        });
        return prev;
    }

    @Override
    public void restore() {
        if (mLocalSaveCount <= 1) return;
        mLocalSaveCount--;
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.restore(); }
        });
    }

    @Override
    public void restoreToCount(final int saveCount) {
        int clamped = saveCount < 1 ? 1 : saveCount;
        while (mLocalSaveCount > clamped) {
            restore();
        }
    }

    @Override
    public void translate(final float dx, final float dy) {
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.translate(dx, dy); }
        });
    }

    @Override
    public void scale(final float sx, final float sy) {
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.scale(sx, sy); }
        });
    }

    @Override
    public void rotate(final float degrees) {
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.rotate(degrees); }
        });
    }

    @Override
    public void skew(final float sx, final float sy) {
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.skew(sx, sy); }
        });
    }

    @Override
    public void concat(Matrix matrix) {
        if (matrix == null) return;
        final Matrix copy = new Matrix(matrix);
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.concat(copy); }
        });
    }

    @Override
    public void setMatrix(Matrix matrix) {
        final Matrix copy = matrix != null ? new Matrix(matrix) : null;
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.setMatrix(copy); }
        });
    }

    @Override
    public boolean clipRect(final float left, final float top, final float right, final float bottom) {
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.clipRect(left, top, right, bottom); }
        });
        return right > left && bottom > top;
    }

    @Override
    public boolean clipRect(final float left, final float top, final float right, final float bottom, final Region.Op op) {
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.clipRect(left, top, right, bottom, op); }
        });
        return right > left && bottom > top;
    }

    @Override
    public boolean clipRect(final int left, final int top, final int right, final int bottom) {
        return clipRect((float) left, (float) top, (float) right, (float) bottom);
    }

    @Override
    public boolean clipRect(Rect rect) {
        if (rect == null) return true;
        return clipRect((float) rect.left, (float) rect.top, (float) rect.right, (float) rect.bottom);
    }

    @Override
    public boolean clipRect(Rect rect, Region.Op op) {
        if (rect == null) return true;
        return clipRect((float) rect.left, (float) rect.top, (float) rect.right, (float) rect.bottom, op);
    }

    @Override
    public boolean clipRect(RectF rect) {
        if (rect == null) return true;
        return clipRect(rect.left, rect.top, rect.right, rect.bottom);
    }

    @Override
    public boolean clipRect(RectF rect, Region.Op op) {
        if (rect == null) return true;
        return clipRect(rect.left, rect.top, rect.right, rect.bottom, op);
    }

    @Override
    public boolean clipOutRect(RectF rect) {
        if (rect == null) return true;
        final RectF copy = new RectF(rect);
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.clipOutRect(copy); }
        });
        return true;
    }

    @Override
    public boolean clipOutRect(Rect rect) {
        if (rect == null) return true;
        final Rect copy = new Rect(rect);
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.clipOutRect(copy); }
        });
        return true;
    }

    @Override
    public boolean clipOutRect(final float left, final float top, final float right, final float bottom) {
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.clipOutRect(left, top, right, bottom); }
        });
        return true;
    }

    @Override
    public boolean clipOutRect(final int left, final int top, final int right, final int bottom) {
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.clipOutRect(left, top, right, bottom); }
        });
        return true;
    }

    @Override
    public boolean clipPath(Path path) {
        if (path == null) return true;
        final Path copy = new Path(path);
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.clipPath(copy); }
        });
        return true;
    }

    @Override
    public boolean clipPath(Path path, final Region.Op op) {
        if (path == null) return true;
        final Path copy = new Path(path);
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.clipPath(copy, op); }
        });
        return true;
    }

    @Override
    public void drawColor(final int color) {
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.drawColor(color); }
        });
    }

    @Override
    public void drawColor(final int color, final PorterDuff.Mode mode) {
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.drawColor(color, mode); }
        });
    }

    @Override
    public void drawColor(final int color, final BlendMode mode) {
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.drawColor(color, mode); }
        });
    }

    @Override
    public void drawARGB(final int a, final int r, final int g, final int b) {
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.drawARGB(a, r, g, b); }
        });
    }

    @Override
    public void drawRGB(final int r, final int g, final int b) {
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.drawRGB(r, g, b); }
        });
    }

    @Override
    public void drawPaint(Paint paint) {
        if (paint == null) return;
        final Paint copy = new Paint(paint);
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.drawPaint(copy); }
        });
    }

    @Override
    public void drawRect(final float left, final float top, final float right, final float bottom, Paint paint) {
        final Paint copy = paint != null ? new Paint(paint) : null;
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.drawRect(left, top, right, bottom, copy); }
        });
    }

    @Override
    public void drawRect(Rect rect, Paint paint) {
        if (rect == null) return;
        drawRect((float) rect.left, (float) rect.top, (float) rect.right, (float) rect.bottom, paint);
    }

    @Override
    public void drawRect(RectF rect, Paint paint) {
        if (rect == null) return;
        drawRect(rect.left, rect.top, rect.right, rect.bottom, paint);
    }

    @Override
    public void drawRoundRect(final float left, final float top, final float right, final float bottom,
                              final float rx, final float ry, Paint paint) {
        final Paint copy = paint != null ? new Paint(paint) : null;
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.drawRoundRect(left, top, right, bottom, rx, ry, copy); }
        });
    }

    @Override
    public void drawRoundRect(RectF rect, float rx, float ry, Paint paint) {
        if (rect == null) return;
        drawRoundRect(rect.left, rect.top, rect.right, rect.bottom, rx, ry, paint);
    }

    @Override
    public void drawOval(final float left, final float top, final float right, final float bottom, Paint paint) {
        final Paint copy = paint != null ? new Paint(paint) : null;
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.drawOval(left, top, right, bottom, copy); }
        });
    }

    @Override
    public void drawOval(RectF oval, Paint paint) {
        if (oval == null) return;
        drawOval(oval.left, oval.top, oval.right, oval.bottom, paint);
    }

    @Override
    public void drawCircle(final float cx, final float cy, final float radius, Paint paint) {
        final Paint copy = paint != null ? new Paint(paint) : null;
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.drawCircle(cx, cy, radius, copy); }
        });
    }

    @Override
    public void drawArc(final float left, final float top, final float right, final float bottom,
                        final float startAngle, final float sweepAngle, final boolean useCenter, Paint paint) {
        final Paint copy = paint != null ? new Paint(paint) : null;
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) {
                target.drawArc(left, top, right, bottom, startAngle, sweepAngle, useCenter, copy);
            }
        });
    }

    @Override
    public void drawArc(RectF oval, float startAngle, float sweepAngle, boolean useCenter, Paint paint) {
        if (oval == null) return;
        drawArc(oval.left, oval.top, oval.right, oval.bottom, startAngle, sweepAngle, useCenter, paint);
    }

    @Override
    public void drawPath(Path path, Paint paint) {
        if (path == null) return;
        final Path pathCopy = new Path(path);
        final Paint paintCopy = paint != null ? new Paint(paint) : null;
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.drawPath(pathCopy, paintCopy); }
        });
    }

    @Override
    public void drawPoint(final float x, final float y, Paint paint) {
        final Paint copy = paint != null ? new Paint(paint) : null;
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.drawPoint(x, y, copy); }
        });
    }

    @Override
    public void drawPoints(float[] pts, int offset, int count, Paint paint) {
        if (pts == null || count <= 0) return;
        final float[] ptsCopy = new float[count];
        System.arraycopy(pts, offset, ptsCopy, 0, count);
        final Paint paintCopy = paint != null ? new Paint(paint) : null;
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.drawPoints(ptsCopy, 0, ptsCopy.length, paintCopy); }
        });
    }

    @Override
    public void drawPoints(float[] pts, Paint paint) {
        if (pts != null) drawPoints(pts, 0, pts.length, paint);
    }

    @Override
    public void drawLine(final float startX, final float startY, final float stopX, final float stopY, Paint paint) {
        final Paint copy = paint != null ? new Paint(paint) : null;
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.drawLine(startX, startY, stopX, stopY, copy); }
        });
    }

    @Override
    public void drawText(final String text, final float x, final float y, Paint paint) {
        if (text == null) return;
        final Paint copy = paint != null ? new Paint(paint) : null;
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.drawText(text, x, y, copy); }
        });
    }

    @Override
    public void drawText(String text, int start, int end, float x, float y, Paint paint) {
        if (text != null) drawText(text.substring(start, end), x, y, paint);
    }

    @Override
    public void drawText(CharSequence text, int start, int end, float x, float y, Paint paint) {
        if (text != null) drawText(text.subSequence(start, end).toString(), x, y, paint);
    }

    @Override
    public void drawText(char[] text, int index, int count, float x, float y, Paint paint) {
        if (text != null) drawText(new String(text, index, count), x, y, paint);
    }

    @Override
    public void drawBitmap(final Bitmap bitmap, final float left, final float top, Paint paint) {
        if (bitmap == null) return;
        final Paint copy = paint != null ? new Paint(paint) : null;
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.drawBitmap(bitmap, left, top, copy); }
        });
    }

    @Override
    public void drawBitmap(Bitmap bitmap, Rect src, Rect dst, Paint paint) {
        if (bitmap == null || dst == null) return;
        drawBitmap(bitmap, src, new RectF(dst), paint);
    }

    @Override
    public void drawBitmap(final Bitmap bitmap, Rect src, RectF dst, Paint paint) {
        if (bitmap == null || dst == null) return;
        final Rect srcCopy = src != null ? new Rect(src) : null;
        final RectF dstCopy = new RectF(dst);
        final Paint paintCopy = paint != null ? new Paint(paint) : null;
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.drawBitmap(bitmap, srcCopy, dstCopy, paintCopy); }
        });
    }

    @Override
    public void drawBitmap(final Bitmap bitmap, Matrix matrix, Paint paint) {
        if (bitmap == null) return;
        final Matrix matCopy = matrix != null ? new Matrix(matrix) : null;
        final Paint paintCopy = paint != null ? new Paint(paint) : null;
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.drawBitmap(bitmap, matCopy, paintCopy); }
        });
    }

    @Override
    public void drawRenderNode(final RenderNode renderNode) {
        if (renderNode == null) return;
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.drawRenderNode(renderNode); }
        });
    }

    @Override
    public void drawPicture(final Picture picture) {
        if (picture == null) return;
        mOps.add(new DrawOp() {
            @Override public void apply(Canvas target) { target.drawPicture(picture); }
        });
    }
}
