package android.graphics;

/** Rounded corner path effect. */
public class CornerPathEffect extends PathEffect {
    private final float mRadius;

    public CornerPathEffect(float radius) {
        mRadius = radius;
    }

    public float getRadius() { return mRadius; }
}
