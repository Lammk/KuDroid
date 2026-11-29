package android.view;

/** Describe touch and pointer events. */














public final class MotionEvent extends InputEvent {
    /** action: down. */
    public static final int ACTION_DOWN = 0;
    /** action: up. */
    public static final int ACTION_UP = 1;
    /** action: move. */
    public static final int ACTION_MOVE = 2;
    /** action: cancel. */
    public static final int ACTION_CANCEL = 3;
    /** action: external. */
    public static final int ACTION_OUTSIDE = 4;
    public static final int ACTION_POINTER_DOWN = 5;
    public static final int ACTION_POINTER_UP = 6;
    public static final int ACTION_HOVER_MOVE = 7;
    public static final int ACTION_SCROLL = 8;
    public static final int ACTION_HOVER_ENTER = 9;
    public static final int ACTION_HOVER_EXIT = 10;
    public static final int ACTION_BUTTON_PRESS = 11;
    public static final int ACTION_BUTTON_RELEASE = 12;
    /** action mask. */
    public static final int ACTION_MASK = 0xff;
    public static final int ACTION_POINTER_INDEX_MASK = 0xff00;
    public static final int ACTION_POINTER_INDEX_SHIFT = 8;

    // Axis identifiers, as passed to getAxisValue. AGDK reads pointer geometry through
    // that call rather than through individual getters, so these have to match Android's
    // numbering or it reads the wrong axis.
    public static final int AXIS_X = 0;
    public static final int AXIS_Y = 1;
    public static final int AXIS_PRESSURE = 2;
    public static final int AXIS_SIZE = 3;
    public static final int AXIS_TOUCH_MAJOR = 4;
    public static final int AXIS_TOUCH_MINOR = 5;
    public static final int AXIS_TOOL_MAJOR = 6;
    public static final int AXIS_TOOL_MINOR = 7;
    public static final int AXIS_ORIENTATION = 8;
    public static final int AXIS_VSCROLL = 9;
    public static final int AXIS_HSCROLL = 10;
    public static final int AXIS_RELATIVE_X = 27;
    public static final int AXIS_RELATIVE_Y = 28;

    public static final int TOOL_TYPE_UNKNOWN = 0;
    public static final int TOOL_TYPE_FINGER = 1;
    public static final int TOOL_TYPE_STYLUS = 2;
    public static final int TOOL_TYPE_MOUSE = 3;
    public static final int TOOL_TYPE_ERASER = 4;

    public static final int FLAG_IS_GENERATED_GESTURE = 0x8;
    public static final int BUTTON_STYLUS_PRIMARY = 0x20;
    public static final int BUTTON_STYLUS_SECONDARY = 0x40;
    public static final int BUTTON_PRIMARY = 1;
    public static final int BUTTON_SECONDARY = 2;
    public static final int BUTTON_TERTIARY = 4;

    public static final int EDGE_TOP = 1;
    public static final int EDGE_BOTTOM = 2;
    public static final int EDGE_LEFT = 4;
    public static final int EDGE_RIGHT = 8;

    public static final int CLASSIFICATION_NONE = 0;
    public static final int CLASSIFICATION_AMBIGUOUS_GESTURE = 1;
    public static final int CLASSIFICATION_DEEP_PRESS = 2;

    /** Device ID reported for every touch. */






    private static final int TOUCHSCREEN_DEVICE_ID = 1;

    private final long mDownTime;
    private int mAction;
    // Pending MOVE events retain the latest positions and event time.
    private float mX;
    private float mY;
    private float mOffsetX;
    private float mOffsetY;
    private float[] mRawXs;
    private float[] mRawYs;
    private long mEventTime;
    private int mSource = InputDevice.SOURCE_TOUCHSCREEN;
    private int mMetaState;
    private int mButtonState;
    private int mFlags;
    private int mEdgeFlags;
    private final int mPointerCount;
    // Per-pointer state, one entry per index in the event's pointer array.
    //
    // Android's contract is getPointerId(i) / getX(i) / getY(i) per pointer. Carrying a
    // single (x, y) for the whole event made every finger report the same position, so a
    // two-finger drag pushed the stick and the camera to the same place: multi-touch
    // could not work at all. mX/mY remain pointer 0's position, which is what the
    // index-less getX()/getY() mean on Android.
    private final int[] mPointerIds;
    private final float[] mPointerXs;
    private final float[] mPointerYs;
    private final float[] mPointerDeltasX;
    private final float[] mPointerDeltasY;

    private MotionEvent(long downTime, long eventTime, int action, float x, float y, int pointerCount) {
        mDownTime = downTime;
        mEventTime = eventTime;
        mAction = action;
        mX = x;
        mY = y;
        if (pointerCount < 1) pointerCount = 1;
        mPointerCount = pointerCount;
        mPointerIds = new int[pointerCount];
        mPointerXs = new float[pointerCount];
        mPointerYs = new float[pointerCount];
        mPointerDeltasX = new float[pointerCount];
        mPointerDeltasY = new float[pointerCount];
        for (int i = 0; i < pointerCount; i++) {
            mPointerIds[i] = i;
            mPointerXs[i] = x;
            mPointerYs[i] = y;
            mPointerDeltasX[i] = 0.0f;
            mPointerDeltasY[i] = 0.0f;
        }
    }

    /**
     * Build an event whose pointers carry their own identity and position.
     *
     * Used by the array-carrying postTouchEvent: the native layer tracks every live
     * finger, so the event it hands over already knows each pointer's id and where it is.
     */
    public static MotionEvent obtainWithPointers(long downTime, long eventTime, int action,
            int[] ids, float[] xs, float[] ys, int pointerCount) {
        if (pointerCount < 1) pointerCount = 1;
        if (ids == null || xs == null || ys == null || ids.length < pointerCount
                || xs.length < pointerCount || ys.length < pointerCount) {
            return new MotionEvent(downTime, eventTime, action, 0f, 0f, pointerCount);
        }
        MotionEvent ev = new MotionEvent(downTime, eventTime, action, xs[0], ys[0], pointerCount);
        for (int i = 0; i < pointerCount; i++) {
            ev.mPointerIds[i] = ids[i];
            ev.mPointerXs[i] = xs[i];
            ev.mPointerYs[i] = ys[i];
        }
        ev.mX = ev.mPointerXs[0];
        ev.mY = ev.mPointerYs[0];
        return ev;
    }

    /**
     * get a motion event.
     */
    public static MotionEvent obtain(int action, float x, float y, long eventTime) {
        return new MotionEvent(eventTime, eventTime, action, x, y, 1);
    }

    public static MotionEvent obtain(long downTime, long eventTime, int action, float x, float y, int metaState) {
        MotionEvent ev = new MotionEvent(downTime, eventTime, action, x, y, 1);
        ev.mMetaState = metaState;
        return ev;
    }

    /** Builds an event from explicit pointer properties and coordinates. */
    public static MotionEvent obtain(long downTime, long eventTime, int action, int pointerCount,
            PointerProperties[] pointerProperties, PointerCoords[] pointerCoords, int metaState,
            int buttonState, float xPrecision, float yPrecision, int deviceId, int edgeFlags,
            int source, int flags) {
        if (pointerCount < 1 || pointerProperties == null || pointerCoords == null
                || pointerProperties.length < pointerCount || pointerCoords.length < pointerCount) {
            throw new IllegalArgumentException("pointerCount must be at least 1 with matching arrays");
        }
        MotionEvent ev = new MotionEvent(downTime, eventTime, action, pointerCoords[0].x,
                pointerCoords[0].y, pointerCount);
        for (int i = 0; i < pointerCount; i++) {
            ev.mPointerIds[i] = pointerProperties[i].id;
            ev.mPointerXs[i] = pointerCoords[i].x;
            ev.mPointerYs[i] = pointerCoords[i].y;
        }
        ev.mMetaState = metaState;
        ev.mButtonState = buttonState;
        ev.mEdgeFlags = edgeFlags;
        ev.mSource = source;
        ev.mFlags = flags;
        return ev;
    }

    public static MotionEvent obtain(long downTime, long eventTime, int action, int pointerCount,
            int[] pointerIds, PointerCoords[] pointerCoords, int metaState, float xPrecision,
            float yPrecision, int deviceId, int edgeFlags, int source, int flags) {
        if (pointerIds == null || pointerIds.length < pointerCount) {
            throw new IllegalArgumentException("pointerIds must hold pointerCount entries");
        }
        PointerProperties[] properties = new PointerProperties[Math.max(0, pointerCount)];
        for (int i = 0; i < properties.length; i++) {
            properties[i] = new PointerProperties();
            properties[i].id = pointerIds[i];
            properties[i].toolType = TOOL_TYPE_FINGER;
        }
        return obtain(downTime, eventTime, action, pointerCount, properties, pointerCoords, metaState,
                0, xPrecision, yPrecision, deviceId, edgeFlags, source, flags);
    }

    /** Copies an event without its historical samples; events here carry none. */
    public static MotionEvent obtainNoHistory(MotionEvent other) {
        return obtain(other);
    }

    public static MotionEvent obtain(long downTime, long eventTime, int action, float x, float y,
            int metaState, int pointerCount) {
        if (pointerCount < 1) pointerCount = 1;
        return new MotionEvent(downTime, eventTime, action, x, y, pointerCount);
    }

    /**
     * Android's own constant, kept for guests that size arrays by it.
     *
     * Nothing here truncates to it: an event carries the fingers the device reported, and
     * a finger missing from the event is one the app cannot see (its index reads as another
     * finger's position). Android's framework asserts on more fingers than this; a translation
     * layer that drops them silently is worse than one that passes them through.
     */
    public static final int MAX_POINTERS = 16;

    /**
     * Copy an event. Our touch pipeline (ActivityThread.postTouchEvent)
     * copies every event before dispatch; without this it died as
     * NoSuchMethodError and no touch ever reached the game.
     */
    public static MotionEvent obtain(MotionEvent other) {
        if (other == null) throw new IllegalArgumentException("other must not be null");
        MotionEvent ev = new MotionEvent(other.mDownTime, other.mEventTime, other.mAction,
                other.mX, other.mY, other.mPointerCount);
        // A copy must carry the per-pointer state too, or every downstream consumer of
        // the copy sees all fingers on pointer 0's position again.
        for (int i = 0; i < other.mPointerCount; i++) {
            ev.mPointerIds[i] = other.mPointerIds[i];
            ev.mPointerXs[i] = other.mPointerXs[i];
            ev.mPointerYs[i] = other.mPointerYs[i];
            ev.mPointerDeltasX[i] = other.mPointerDeltasX[i];
            ev.mPointerDeltasY[i] = other.mPointerDeltasY[i];
        }
        ev.mOffsetX = other.mOffsetX;
        ev.mOffsetY = other.mOffsetY;
        ev.mSource = other.mSource;
        ev.mMetaState = other.mMetaState;
        ev.mButtonState = other.mButtonState;
        ev.mFlags = other.mFlags;
        ev.mEdgeFlags = other.mEdgeFlags;
        ev.mRawXs = other.mRawXs == null ? null : other.mRawXs.clone();
        ev.mRawYs = other.mRawYs == null ? null : other.mRawYs.clone();
        return ev;
    }

    public void offsetLocation(float dx, float dy) {
        mX += dx;
        mY += dy;
        mOffsetX += dx;
        mOffsetY += dy;
        for (int i = 0; i < mPointerCount; ++i) {
            mPointerXs[i] += dx;
            mPointerYs[i] += dy;
        }
    }

    public void setAction(int action) {
        mAction = action;
    }

    /** Transform local pointer coordinates while retaining raw screen coordinates. */
    public void transform(android.graphics.Matrix matrix) {
        if (matrix == null) throw new IllegalArgumentException("matrix must not be null");
        if (mRawXs == null) {
            mRawXs = new float[mPointerCount];
            mRawYs = new float[mPointerCount];
            for (int i = 0; i < mPointerCount; i++) {
                mRawXs[i] = mPointerXs[i] - mOffsetX;
                mRawYs[i] = mPointerYs[i] - mOffsetY;
            }
        }
        float[] points = new float[mPointerCount * 2];
        float[] deltas = new float[mPointerCount * 2];
        for (int i = 0; i < mPointerCount; i++) {
            points[i * 2] = mPointerXs[i]; points[i * 2 + 1] = mPointerYs[i];
            deltas[i * 2] = mPointerDeltasX[i]; deltas[i * 2 + 1] = mPointerDeltasY[i];
        }
        matrix.mapPoints(points);
        matrix.mapVectors(deltas);
        for (int i = 0; i < mPointerCount; i++) {
            mPointerXs[i] = points[i * 2]; mPointerYs[i] = points[i * 2 + 1];
            mPointerDeltasX[i] = deltas[i * 2]; mPointerDeltasY[i] = deltas[i * 2 + 1];
        }
        mX = mPointerXs[0]; mY = mPointerYs[0];
    }

    /**
     * Coalesce a drag: fold a newer MOVE sample into this pending event.
     * Called only for ACTION_MOVE on an event still sitting in the Looper queue —
     * never on one already dispatched.
     */
    public void updateCoalescedMove(float x, float y, long eventTime) {
        mPointerDeltasX[0] += (x - mX);
        mPointerDeltasY[0] += (y - mY);
        mX = x;
        mY = y;
        mPointerXs[0] = x;
        mPointerYs[0] = y;
        mEventTime = eventTime;
    }

    /**
     * Fold a newer multi-finger MOVE sample: every pointer moves, not just the first.
     * Returns false when the pointer set does not match this event, which happens when a
     * finger went down or up between the two samples — the caller must queue a new event
     * instead of folding, or the lost finger would keep a stale position forever.
     */
    public boolean updateCoalescedMove(int pointerCount, int[] ids, float[] xs, float[] ys,
            long eventTime) {
        if (ids == null || xs == null || ys == null) return false;
        if (pointerCount < 1 || pointerCount > mPointerCount) return false;
        if (ids.length < pointerCount || xs.length < pointerCount || ys.length < pointerCount) {
            return false;
        }
        if (pointerCount != mPointerCount) return false;
        for (int i = 0; i < pointerCount; i++) {
            if (mPointerIds[i] != ids[i]) return false;
        }
        for (int i = 0; i < pointerCount; i++) {
            mPointerDeltasX[i] += (xs[i] - mPointerXs[i]);
            mPointerDeltasY[i] += (ys[i] - mPointerYs[i]);
            mPointerXs[i] = xs[i];
            mPointerYs[i] = ys[i];
        }
        mX = mPointerXs[0];
        mY = mPointerYs[0];
        mEventTime = eventTime;
        return true;
    }

    /**
     * returns action.
     */
    public int getAction() {
        return mAction;
    }

    /** Action with the pointer index stripped off. */
    public int getActionMasked() {
        return mAction & ACTION_MASK;
    }

    /** Index of the pointer this action refers to, encoded in the upper action bits. */
    public int getActionIndex() {
        return (mAction & ACTION_POINTER_INDEX_MASK) >> ACTION_POINTER_INDEX_SHIFT;
    }

    /**
     * returns x coordinates.
     */
    public float getX() {
        return mX;
    }

    /**
     * returns the x coordinate for a pointer.
     */
    public float getX(int pointerIndex) {
        return mPointerXs[clampIndex(pointerIndex)];
    }

    // Out-of-range indices clamp instead of throwing: the guest's index comes from the
    // action it just read, and a stale index would otherwise abort the process. Real
    // Android asserts here, but an aborted translation layer is worse than a clamped read.
    private int clampIndex(int pointerIndex) {
        if (pointerIndex < 0) return 0;
        if (pointerIndex >= mPointerCount) return mPointerCount - 1;
        return pointerIndex;
    }

    /**
     * returns the y coordinate.
     */
    public float getY() {
        return mY;
    }

    /**
     * returns the y coordinate for a pointer.
     */
    public float getY(int pointerIndex) {
        return mPointerYs[clampIndex(pointerIndex)];
    }

    /** Coordinates before translation into a child view. */
    public float getRawX() {
        return getRawX(0);
    }

    public float getRawY() {
        return getRawY(0);
    }

    public float getRawX(int pointerIndex) {
        return mRawXs == null ? getX(pointerIndex) - mOffsetX : mRawXs[pointerIndex];
    }

    public float getRawY(int pointerIndex) {
        return mRawYs == null ? getY(pointerIndex) - mOffsetY : mRawYs[pointerIndex];
    }

    /**
     * returns event time.
     */
    public long getEventTime() {
        return mEventTime;
    }

    /**
     * returns down time.
     */
    public long getDownTime() {
        return mDownTime;
    }

    /**
     * returns the number of pointers.
     */
    public int getPointerCount() {
        return mPointerCount;
    }

    /** Identifier that follows one finger across a gesture. */






    public int getPointerId(int pointerIndex) {
        return mPointerIds[clampIndex(pointerIndex)];
    }

    public int findPointerIndex(int pointerId) {
        for (int i = 0; i < mPointerCount; i++) {
            if (mPointerIds[i] == pointerId) return i;
        }
        return -1;
    }

    /** A finger, since the only input the runtime synthesises is touch. */
    public int getToolType(int pointerIndex) {
        return TOOL_TYPE_FINGER;
    }

    public int getDeviceId() {
        return TOUCHSCREEN_DEVICE_ID;
    }

    public InputDevice getDevice() {
        return InputDevice.getDevice(TOUCHSCREEN_DEVICE_ID);
    }

    public int getSource() {
        return mSource;
    }

    public void setSource(int source) {
        mSource = source;
    }

    public int getFlags() {
        return mFlags;
    }

    public int getMetaState() {
        return mMetaState;
    }

    /** Touch input reports no buttons unless an app-built event carries some. */
    public int getButtonState() {
        return mButtonState;
    }

    public int getActionButton() {
        return 0;
    }

    /** Nothing here classifies gestures, and NONE is Android's answer for that. */
    public int getClassification() {
        return CLASSIFICATION_NONE;
    }

    /** Edge detection is a hardware feature with no iOS counterpart. */
    public int getEdgeFlags() {
        return mEdgeFlags;
    }

    public void setEdgeFlags(int flags) {
        mEdgeFlags = flags;
    }

    public void getPointerCoords(int pointerIndex, PointerCoords outPointerCoords) {
        outPointerCoords.clear();
        outPointerCoords.x = getX(pointerIndex);
        outPointerCoords.y = getY(pointerIndex);
        outPointerCoords.pressure = getPressure(pointerIndex);
        outPointerCoords.size = getSize(pointerIndex);
    }

    public void getPointerProperties(int pointerIndex, PointerProperties outPointerProperties) {
        outPointerProperties.id = getPointerId(pointerIndex);
        outPointerProperties.toolType = getToolType(pointerIndex);
    }

    /** Pointer coordinates of one pointer, as used to build or read events. */
    public static final class PointerCoords {
        public float x;
        public float y;
        public float pressure;
        public float size;
        public float touchMajor;
        public float touchMinor;
        public float toolMajor;
        public float toolMinor;
        public float orientation;
        public float relativeX;
        public float relativeY;

        public PointerCoords() {}

        public PointerCoords(PointerCoords other) {
            copyFrom(other);
        }

        public void clear() {
            x = y = pressure = size = touchMajor = touchMinor = toolMajor = toolMinor = orientation = 0f;
            relativeX = relativeY = 0f;
        }

        public void copyFrom(PointerCoords other) {
            x = other.x;
            y = other.y;
            pressure = other.pressure;
            size = other.size;
            touchMajor = other.touchMajor;
            touchMinor = other.touchMinor;
            toolMajor = other.toolMajor;
            toolMinor = other.toolMinor;
            orientation = other.orientation;
            relativeX = other.relativeX;
            relativeY = other.relativeY;
        }

        public float getAxisValue(int axis) {
            switch (axis) {
                case AXIS_X: return x;
                case AXIS_Y: return y;
                case AXIS_PRESSURE: return pressure;
                case AXIS_SIZE: return size;
                case AXIS_TOUCH_MAJOR: return touchMajor;
                case AXIS_TOUCH_MINOR: return touchMinor;
                case AXIS_TOOL_MAJOR: return toolMajor;
                case AXIS_TOOL_MINOR: return toolMinor;
                case AXIS_ORIENTATION: return orientation;
                case AXIS_RELATIVE_X: return relativeX;
                case AXIS_RELATIVE_Y: return relativeY;
                default: return 0f;
            }
        }

        public void setAxisValue(int axis, float value) {
            switch (axis) {
                case AXIS_X: x = value; break;
                case AXIS_Y: y = value; break;
                case AXIS_PRESSURE: pressure = value; break;
                case AXIS_SIZE: size = value; break;
                case AXIS_TOUCH_MAJOR: touchMajor = value; break;
                case AXIS_TOUCH_MINOR: touchMinor = value; break;
                case AXIS_TOOL_MAJOR: toolMajor = value; break;
                case AXIS_TOOL_MINOR: toolMinor = value; break;
                case AXIS_ORIENTATION: orientation = value; break;
                case AXIS_RELATIVE_X: relativeX = value; break;
                case AXIS_RELATIVE_Y: relativeY = value; break;
                default: break;
            }
        }
    }

    /** Identity and tool type of one pointer. */
    public static final class PointerProperties {
        public int id = -1;
        public int toolType = TOOL_TYPE_UNKNOWN;

        public PointerProperties() {}

        public PointerProperties(PointerProperties other) {
            copyFrom(other);
        }

        public void clear() {
            id = -1;
            toolType = TOOL_TYPE_UNKNOWN;
        }

        public void copyFrom(PointerProperties other) {
            id = other.id;
            toolType = other.toolType;
        }

        @Override
        public boolean equals(Object other) {
            if (!(other instanceof PointerProperties)) return false;
            PointerProperties p = (PointerProperties) other;
            return id == p.id && toolType == p.toolType;
        }

        @Override
        public int hashCode() {
            return id | (toolType << 8);
        }
    }

    /**
     * Coordinates are delivered one event at a time, never batched, so there is no
     * history. Returning 0 is what makes the getHistorical* methods below unreachable;
     * a non-zero answer would invite reads of samples that do not exist.
     */
    public int getHistorySize() {
        return 0;
    }

    public long getHistoricalEventTime(int pos) {
        return mEventTime;
    }

    public float getHistoricalX(int pos) {
        return mX;
    }

    public float getHistoricalY(int pos) {
        return mY;
    }

    public float getHistoricalX(int pointerIndex, int pos) {
        return getX(pointerIndex);
    }

    public float getHistoricalY(int pointerIndex, int pos) {
        return getY(pointerIndex);
    }

    public float getHistoricalAxisValue(int axis, int pointerIndex, int pos) {
        return getAxisValue(axis, pointerIndex);
    }

    /**
     * Scale factor between reported coordinates and physical pixels.
     *
     * 1.0 because coordinates are already in pixels. Zero would be the dangerous answer:
     * guests divide by this to convert to device units.
     */
    public float getXPrecision() {
        return 1.0f;
    }

    public float getYPrecision() {
        return 1.0f;
    }

    /** Full contact, which is all a capacitive digitiser without force reports can say. */
    public float getPressure() {
        return 1.0f;
    }

    public float getPressure(int pointerIndex) {
        return 1.0f;
    }

    public float getSize() {
        return 1.0f;
    }

    public float getSize(int pointerIndex) {
        return 1.0f;
    }

    public float getOrientation() {
        return 0.0f;
    }

    public float getOrientation(int pointerIndex) {
        return 0.0f;
    }

    /** Contact patch long/short axis in pixels. */





    public float getTouchMajor() {
        return 10.0f;
    }

    public float getTouchMajor(int pointerIndex) {
        return 10.0f;
    }

    public float getTouchMinor() {
        return 10.0f;
    }

    public float getTouchMinor(int pointerIndex) {
        return 10.0f;
    }

    /**
     * Axis value, the route AGDK uses to read pointer geometry.
     *
     * X and Y come from the event; the contact-shape axes report no measurement rather
     * than a fabricated size, since nothing here measures the contact patch.
     */
    public float getAxisValue(int axis) {
        return getAxisValue(axis, 0);
    }

    public float getAxisValue(int axis, int pointerIndex) {
        int idx = clampIndex(pointerIndex);
        switch (axis) {
            case AXIS_X: return getX(idx);
            case AXIS_Y: return getY(idx);
            case AXIS_PRESSURE: return 1.0f;
            case AXIS_SIZE: return 1.0f;
            case AXIS_RELATIVE_X: return mPointerDeltasX != null ? mPointerDeltasX[idx] : 0.0f;
            case AXIS_RELATIVE_Y: return mPointerDeltasY != null ? mPointerDeltasY[idx] : 0.0f;
            default: return 0.0f;
        }
    }

    /**
     * event recycling.
     */
    public void recycle() {
    }

    @Override
    public String toString() {
        return "MotionEvent{action=" + mAction + " x=" + mX + " y=" + mY + "}";
    }
}
