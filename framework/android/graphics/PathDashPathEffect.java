package android.graphics;

/** Stamps a shape path repeatedly along a stroked path. */
public class PathDashPathEffect extends PathEffect {
    public enum Style {
        TRANSLATE(0),
        ROTATE(1),
        MORPH(2);

        final int native_style;
        Style(int value) { native_style = value; }
    }

    private final Path mShape;
    private final float mAdvance;
    private final float mPhase;
    private final Style mStyle;

    public PathDashPathEffect(Path shape, float advance, float phase, Style style) {
        mShape = shape;
        mAdvance = advance;
        mPhase = phase;
        mStyle = style;
    }

    public Path getShape() { return mShape; }
    public float getAdvance() { return mAdvance; }
    public float getPhase() { return mPhase; }
    public Style getStyle() { return mStyle; }
}
