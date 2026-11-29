package android.graphics;

/** Combines two PathEffects sequentially. */
public class ComposePathEffect extends PathEffect {
    private final PathEffect mOuter;
    private final PathEffect mInner;

    public ComposePathEffect(PathEffect outerpe, PathEffect innerpe) {
        mOuter = outerpe;
        mInner = innerpe;
    }

    public PathEffect getOuter() { return mOuter; }
    public PathEffect getInner() { return mInner; }
}
