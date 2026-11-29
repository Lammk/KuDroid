package android.graphics;

/** Color space descriptors used by ColorLong and Bitmap color management. */
public class ColorSpace {
    public static final int MIN_ID = -1;
    public static final int MAX_ID = 63;

    public enum Named {
        SRGB,
        LINEAR_SRGB,
        EXTENDED_SRGB,
        LINEAR_EXTENDED_SRGB,
        BT709,
        BT2020,
        DCI_P3,
        DISPLAY_P3,
        NTSC_1953,
        SMPTE_C,
        ADOBE_RGB,
        PRO_PHOTO_RGB,
        ACES,
        ACESCG,
        CIE_XYZ,
        CIE_LAB,
        BT2020_HLG,
        BT2020_PQ
    }

    private static final ColorSpace[] sNamedSpaces = new ColorSpace[Named.values().length];

    static {
        Named[] vals = Named.values();
        for (int i = 0; i < vals.length; i++) {
            sNamedSpaces[i] = new ColorSpace(vals[i].name(), i);
        }
    }

    private final String mName;
    private final int mId;

    public ColorSpace() {
        this("sRGB", 0);
    }

    protected ColorSpace(String name, int id) {
        mName = name != null ? name : "";
        mId = id;
    }

    public static ColorSpace get(Named name) {
        if (name == null) throw new NullPointerException("name == null");
        return sNamedSpaces[name.ordinal()];
    }

    static ColorSpace get(int id) {
        if (id >= 0 && id < sNamedSpaces.length) {
            return sNamedSpaces[id];
        }
        return sNamedSpaces[0];
    }

    public String getName() { return mName; }
    public int getId() { return mId; }
    public boolean isSrgb() { return mId == Named.SRGB.ordinal(); }

    public boolean isWideGamut() {
        return mId != Named.SRGB.ordinal()
                && mId != Named.LINEAR_SRGB.ordinal()
                && mId != Named.BT709.ordinal()
                && mId != Named.SMPTE_C.ordinal();
    }

    @Override
    public boolean equals(Object o) {
        if (this == o) return true;
        if (!(o instanceof ColorSpace)) return false;
        ColorSpace other = (ColorSpace) o;
        return mId == other.mId && mName.equals(other.mName);
    }

    @Override
    public int hashCode() {
        return 31 * mName.hashCode() + mId;
    }

    @Override
    public String toString() {
        return mName + " (id=" + mId + ")";
    }
}
