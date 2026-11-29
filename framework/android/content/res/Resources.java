package android.content.res;

import android.util.AttributeSet;
import android.util.DisplayMetrics;
import android.util.TypedValue;
import android.view.Display;
import java.io.ByteArrayInputStream;
import java.io.InputStream;

public class Resources {
    private static volatile Resources sSystem;

    public static int selectDefaultTheme(int current, int targetSdkVersion) {
        if (current != 0) return current;
        String name = targetSdkVersion < 11 ? "Theme" : targetSdkVersion < 14 ? "Theme.Holo"
                : targetSdkVersion < 24 ? "Theme.DeviceDefault" : "Theme.DeviceDefault.Light.DarkActionBar";
        return getSystem().getIdentifier(name, "style", "android");
    }

    public static int selectSystemTheme(int current, int targetSdkVersion,
            int original, int holo, int dark, int deviceDefault) {
        if (current != 0) return current;
        return targetSdkVersion < 11 ? original : targetSdkVersion < 14 ? holo
                : targetSdkVersion < 24 ? dark : deviceDefault;
    }

    private final DisplayMetrics mMetrics = new DisplayMetrics();
    private final Configuration mConfiguration = new Configuration();
    private final AssetManager mAssets;
    private volatile int mConfigurationRevision;
    private final Theme mTheme = new Theme(this);

    private final java.util.HashMap<Integer, StyleData> mStyleCache = new java.util.HashMap<>();
    private final java.util.HashMap<Integer, String> mPoolStrings = new java.util.HashMap<>();
    private final java.util.HashMap<Integer, CompiledXmlResourceParser.Template> mXmlTemplates =
            new java.util.HashMap<>();
    private final java.util.HashMap<String, android.graphics.Bitmap> mBitmapCache =
            new java.util.HashMap<>();
    private final java.util.HashMap<Integer, ColorStateList> mColorStateListCache =
            new java.util.HashMap<>();

    private static native int nativeGetIdentifier(String name, String type, String packageName, String directory);
    private static native String nativeGetResourceName(int id, String directory);
    private static native byte[] nativeReadResource(String path, String directory);

    private static native int[] nativeGetStyle(int id, String locale, Configuration config, int sdk, String directory);
    private static native int[] nativeGetArray(int id, String locale, Configuration config, int sdk, String directory);
    private static native String nativeGetQuantityString(int id, int quantity, String locale, Configuration config, int sdk, String directory);
    private static native String nativeGetPoolString(int index, String directory);
    private static native boolean nativeGetValue(int id, String locale, TypedValue output,
                                                  boolean resolve, Configuration config, int sdk, String directory);
    private static native int nativeGetDarkMode();

    private String localeName() {
        return mConfiguration.locale != null ? mConfiguration.locale.toString() : "";
    }

    private String getPoolString(int index) {
        synchronized (mPoolStrings) {
            if (mPoolStrings.containsKey(index)) {
                return mPoolStrings.get(index);
            }
        }
        String text = nativeGetPoolString(index, mAssets.getResourceDirectory());
        synchronized (mPoolStrings) {
            mPoolStrings.put(index, text);
        }
        return text;
    }

    boolean loadValue(int id, TypedValue output, boolean resolve) {
        return nativeGetValue(id, localeName(), output, resolve, mConfiguration,
                android.os.Build.VERSION.SDK_INT, mAssets.getResourceDirectory());
    }

    public Resources() {
        this(new AssetManager(), null, null);
    }

    public Resources(AssetManager assets, DisplayMetrics metrics, Configuration config) {
        mAssets = assets != null ? assets : new AssetManager();
        if (metrics != null) mMetrics.setTo(metrics);
        else {
            try { new Display().getMetrics(mMetrics); } catch (Throwable ignored) {}
        }
        if (config != null) mConfiguration.setTo(config);
        else {
            mConfiguration.setToDefaults();
            mConfiguration.locale = java.util.Locale.getDefault();
            mConfiguration.touchscreen = Configuration.TOUCHSCREEN_FINGER;
            mConfiguration.keyboard = Configuration.KEYBOARD_NOKEYS;
            mConfiguration.keyboardHidden = Configuration.KEYBOARDHIDDEN_YES;
            mConfiguration.hardKeyboardHidden = Configuration.HARDKEYBOARDHIDDEN_YES;
            mConfiguration.navigation = Configuration.NAVIGATION_NONAV;
            mConfiguration.navigationHidden = Configuration.NAVIGATIONHIDDEN_YES;
            mConfiguration.screenLayout = Configuration.SCREENLAYOUT_SIZE_NORMAL;
            int nightMode = Configuration.UI_MODE_NIGHT_NO;
            try {
                if (nativeGetDarkMode() != 0) {
                    nightMode = Configuration.UI_MODE_NIGHT_YES;
                }
            } catch (Throwable ignored) {}
            mConfiguration.uiMode = Configuration.UI_MODE_TYPE_NORMAL | nightMode;
            mConfiguration.colorMode = Configuration.COLOR_MODE_WIDE_COLOR_GAMUT_NO | Configuration.COLOR_MODE_HDR_NO;
            deriveConfiguration(mConfiguration, mMetrics);
        }
    }

    public static Resources getSystem() {
        Resources sys = sSystem;
        if (sys == null) {
            synchronized (Resources.class) {
                sys = sSystem;
                if (sys == null) {
                    sys = new Resources();
                    sSystem = sys;
                }
            }
        }
        return sys;
    }

    public DisplayMetrics getDisplayMetrics() { return mMetrics; }
    public Configuration getConfiguration() { return mConfiguration; }
    public AssetManager getAssets() { return mAssets; }

    public String getString(int id) {
        TypedValue value = new TypedValue();
        if (!loadValue(id, value, true) || value.type != TypedValue.TYPE_STRING || value.string == null) {
            throw new NotFoundException("string resource 0x" + Integer.toHexString(id));
        }
        return value.string.toString();
    }

    public String getString(int id, Object... formatArgs) {
        String value = getString(id);
        java.util.Locale locale = mConfiguration.locale != null
                ? mConfiguration.locale : java.util.Locale.getDefault();
        return String.format(locale, value, formatArgs);
    }

    public CharSequence getQuantityText(int id, int quantity) throws NotFoundException {
        String value = nativeGetQuantityString(id, quantity, localeName(), mConfiguration,
                android.os.Build.VERSION.SDK_INT, mAssets.getResourceDirectory());
        if (value == null) {
            throw new NotFoundException("plural resource 0x" + Integer.toHexString(id));
        }
        return value;
    }

    public String getQuantityString(int id, int quantity) throws NotFoundException {
        return getQuantityText(id, quantity).toString();
    }

    public String getQuantityString(int id, int quantity, Object... formatArgs) throws NotFoundException {
        String raw = getQuantityString(id, quantity);
        java.util.Locale locale = mConfiguration.locale != null
                ? mConfiguration.locale : java.util.Locale.getDefault();
        return String.format(locale, raw, formatArgs);
    }

    private TypedValue[] loadArrayValues(int id) throws NotFoundException {
        int[] raw = nativeGetArray(id, localeName(), mConfiguration,
                android.os.Build.VERSION.SDK_INT, mAssets.getResourceDirectory());
        if (raw == null) {
            throw new NotFoundException("array resource 0x" + Integer.toHexString(id));
        }
        int count = raw.length / 3;
        TypedValue[] values = new TypedValue[count];
        for (int i = 0; i < count; i++) {
            TypedValue tv = new TypedValue();
            tv.type = raw[i * 3];
            tv.data = raw[i * 3 + 1];
            tv.resourceId = raw[i * 3 + 2];
            tv.assetCookie = 1;
            if (tv.type == TypedValue.TYPE_STRING) {
                if ((tv.resourceId >>> 24) == 1 && tv.data == 0) {
                    try { tv.string = getString(tv.resourceId); } catch (NotFoundException ignored) {}
                } else {
                    tv.string = getPoolString(tv.data);
                }
            }
            values[i] = tv;
        }
        return values;
    }

    public String[] getStringArray(int id) throws NotFoundException {
        TypedValue[] values = loadArrayValues(id);
        String[] out = new String[values.length];
        for (int i = 0; i < values.length; i++) {
            CharSequence cs = values[i].coerceToString();
            out[i] = cs != null ? cs.toString() : "";
        }
        return out;
    }

    public CharSequence getText(int id) { return getString(id); }

    public CharSequence getText(int id, CharSequence def) {
        TypedValue value = new TypedValue();
        return loadValue(id, value, true) && value.type == TypedValue.TYPE_STRING
                && value.string != null ? value.string : def;
    }

    public CharSequence[] getTextArray(int id) throws NotFoundException {
        TypedValue[] values = loadArrayValues(id);
        CharSequence[] out = new CharSequence[values.length];
        for (int i = 0; i < values.length; i++) {
            CharSequence cs = values[i].coerceToString();
            out[i] = cs != null ? cs : "";
        }
        return out;
    }

    public int[] getIntArray(int id) throws NotFoundException {
        int[] raw = nativeGetArray(id, localeName(), mConfiguration,
                android.os.Build.VERSION.SDK_INT, mAssets.getResourceDirectory());
        if (raw == null) {
            throw new NotFoundException("int-array resource 0x" + Integer.toHexString(id));
        }
        int count = raw.length / 3;
        int[] out = new int[count];
        for (int i = 0; i < count; i++) {
            out[i] = raw[i * 3 + 1];
        }
        return out;
    }

    public int getIdentifier(String name, String defType, String defPackage) {
        if (name == null) throw new NullPointerException("name is null");
        try {
            return Integer.parseInt(name);
        } catch (NumberFormatException ignored) {
        }
        String entry = name;
        String type = defType;
        String pkg = defPackage;
        int colon = entry.indexOf(':');
        if (colon >= 0) {
            pkg = entry.substring(0, colon);
            entry = entry.substring(colon + 1);
        }
        int slash = entry.indexOf('/');
        if (slash >= 0) {
            type = entry.substring(0, slash);
            entry = entry.substring(slash + 1);
        }
        if ("alertTitle".equals(entry) && ("id".equals(type) || type == null)
                && ("android".equals(pkg) || pkg == null)) {
            return 0x01020027;
        }
        if ("ok".equals(entry) && ("string".equals(type) || type == null)
                && ("android".equals(pkg) || pkg == null)) {
            return 0x0104000a;
        }
        if ("cancel".equals(entry) && ("string".equals(type) || type == null)
                && ("android".equals(pkg) || pkg == null)) {
            return 0x01040000;
        }
        return nativeGetIdentifier(name, defType != null ? defType : "",
                defPackage != null ? defPackage : "", mAssets.getResourceDirectory());
    }

    public int getColor(int id) {
        ColorStateList list = getColorStateList(id, null);
        if (list == null) throw new NotFoundException("color resource 0x" + Integer.toHexString(id));
        return list.getDefaultColor();
    }

    public int getColor(int id, Theme theme) {
        TypedValue value = new TypedValue();
        if (loadValue(id, value, true) && value.type == TypedValue.TYPE_STRING) {
            ColorStateList list = getColorStateList(id, theme);
            if (list != null) return list.getDefaultColor();
        }
        return getColor(id);
    }

    public ColorStateList getColorStateList(int id) {
        return getColorStateList(id, null);
    }

    public ColorStateList getColorStateList(int id, Theme theme) {
        if (theme == null) {
            synchronized (mColorStateListCache) {
                ColorStateList cached = mColorStateListCache.get(id);
                if (cached != null) return cached;
            }
        }
        TypedValue value = new TypedValue();
        if (!loadValue(id, value, true)) return null;
        if (value.type >= TypedValue.TYPE_FIRST_COLOR_INT
                && value.type <= TypedValue.TYPE_LAST_COLOR_INT) {
            ColorStateList list = ColorStateList.valueOf(value.data);
            if (theme == null) {
                synchronized (mColorStateListCache) { mColorStateListCache.put(id, list); }
            }
            return list;
        }
        if (value.type == TypedValue.TYPE_STRING && value.string != null
                && value.string.toString().endsWith(".xml")) {
            XmlResourceParser parser = getXml(id);
            try {
                ColorStateList list = ColorStateList.createFromXml(this, parser, theme);
                if (theme == null && list != null) {
                    synchronized (mColorStateListCache) { mColorStateListCache.put(id, list); }
                }
                return list;
            } catch (org.xmlpull.v1.XmlPullParserException | java.io.IOException e) {
                throw new NotFoundException("Invalid color state list " + value.string + ": "
                        + e.getMessage());
            } finally {
                parser.close();
            }
        }
        return null;
    }

    private TypedValue valueOf(int id, int type) throws NotFoundException {
        TypedValue value = new TypedValue();
        getValue(id, value, true);
        if (type == TypedValue.TYPE_FIRST_INT
                ? value.type >= TypedValue.TYPE_FIRST_INT && value.type <= TypedValue.TYPE_LAST_INT
                : value.type == type) {
            return value;
        }
        throw new NotFoundException("Resource ID #0x" + Integer.toHexString(id)
                + " type #0x" + Integer.toHexString(value.type) + " is not valid");
    }

    public float getDimension(int id) throws NotFoundException {
        return TypedValue.complexToDimension(valueOf(id, TypedValue.TYPE_DIMENSION).data, mMetrics);
    }

    public int getDimensionPixelSize(int id) throws NotFoundException {
        return TypedValue.complexToDimensionPixelSize(
                valueOf(id, TypedValue.TYPE_DIMENSION).data, mMetrics);
    }

    public int getDimensionPixelOffset(int id) throws NotFoundException {
        return TypedValue.complexToDimensionPixelOffset(
                valueOf(id, TypedValue.TYPE_DIMENSION).data, mMetrics);
    }

    public boolean getBoolean(int id) throws NotFoundException {
        return valueOf(id, TypedValue.TYPE_FIRST_INT).data != 0;
    }

    public int getInteger(int id) throws NotFoundException {
        return valueOf(id, TypedValue.TYPE_FIRST_INT).data;
    }

    public float getFraction(int id, int base, int pbase) throws NotFoundException {
        return TypedValue.complexToFraction(
                valueOf(id, TypedValue.TYPE_FRACTION).data, base, pbase);
    }

    public InputStream openRawResource(int id) { return openRawResource(id, null); }

    public byte[] readResource(String path) {
        return nativeReadResource(path, mAssets.getResourceDirectory());
    }

    public InputStream openRawResource(int id, TypedValue value) {
        try {
            if (value == null) {
                value = new TypedValue();
            }
            getValue(id, value, true);
            if (value.string != null) {
                byte[] data = nativeReadResource(value.string.toString(), mAssets.getResourceDirectory());
                if (data != null) {
                    return new ByteArrayInputStream(data);
                }
            }
        } catch (Throwable ignored) {}
        return new ByteArrayInputStream(new byte[0]);
    }

    public AssetFileDescriptor openRawResourceFd(int id) { return null; }

    public android.graphics.drawable.Drawable getDrawable(int id) { return getDrawable(id, null); }

    public android.graphics.drawable.Drawable getDrawable(int id, Theme theme) {
        TypedValue value = new TypedValue();
        getValue(id, value, true);
        if (value.type >= 28 && value.type <= 31) {
            return new android.graphics.drawable.ColorDrawable(value.data);
        }
        if (value.type != TypedValue.TYPE_STRING || value.string == null) {
            throw new NotFoundException("Invalid drawable resource 0x" + Integer.toHexString(id));
        }
        String path = value.string.toString();
        if (!path.endsWith(".xml")) {
            android.graphics.Bitmap bm;
            synchronized (mBitmapCache) {
                bm = mBitmapCache.get(path);
            }
            if (bm == null) {
                byte[] data = nativeReadResource(path, mAssets.getResourceDirectory());
                if (data != null && data.length > 0) {
                    bm = android.graphics.BitmapFactory.decodeByteArray(data, 0, data.length);
                    if (bm != null) {
                        synchronized (mBitmapCache) { mBitmapCache.put(path, bm); }
                    }
                }
            }
            if (bm != null) {
                return new android.graphics.drawable.BitmapDrawable(this, bm);
            }
            android.util.Log.w("Resources", "Undecoded bitmap drawable " + path);
            return new android.graphics.drawable.BitmapDrawable();
        }
        XmlResourceParser parser = getXml(id);
        try {
            while (parser.next() != org.xmlpull.v1.XmlPullParser.START_TAG
                    && parser.getEventType() != org.xmlpull.v1.XmlPullParser.END_DOCUMENT) {}
            return android.graphics.drawable.DrawableInflater.create(this, parser, theme);
        } catch (org.xmlpull.v1.XmlPullParserException | java.io.IOException e) {
            throw new NotFoundException("Invalid drawable XML " + path + ": " + e.getMessage());
        } finally {
            parser.close();
        }
    }

    public String getResourceName(int resid) throws NotFoundException {
        String name = nativeGetResourceName(resid, mAssets.getResourceDirectory());
        if (name == null) {
            throw new NotFoundException("Unable to find resource ID #0x" + Integer.toHexString(resid));
        }
        return name;
    }

    public String getResourceTypeName(int resid) throws NotFoundException {
        String name = getResourceName(resid);
        return name.substring(name.indexOf(':') + 1, name.indexOf('/'));
    }

    public String getResourceEntryName(int resid) throws NotFoundException {
        String name = getResourceName(resid);
        return name.substring(name.indexOf('/') + 1);
    }

    public String getResourcePackageName(int resid) throws NotFoundException {
        String name = getResourceName(resid);
        return name.substring(0, name.indexOf(':'));
    }

    public void getValue(int id, TypedValue outValue, boolean resolveRefs)
            throws NotFoundException {
        if (outValue == null) throw new NullPointerException();
        if (!loadValue(id, outValue, resolveRefs)) {
            throw new NotFoundException("resource id 0x" + Integer.toHexString(id));
        }
    }

    public void getValue(String name, TypedValue outValue, boolean resolveRefs)
            throws NotFoundException {
        int id = getIdentifier(name, "string", null);
        getValue(id, outValue, resolveRefs);
    }

    public XmlResourceParser getXml(int id) throws NotFoundException {
        CompiledXmlResourceParser.Template cached;
        synchronized (mXmlTemplates) {
            cached = mXmlTemplates.get(id);
        }
        if (cached != null) {
            return new CompiledXmlResourceParser(cached);
        }
        TypedValue value = new TypedValue();
        getValue(id, value, true);
        if (value.type != TypedValue.TYPE_STRING || value.string == null) {
            throw new NotFoundException("Not an XML resource 0x" + Integer.toHexString(id));
        }
        byte[] data = nativeReadResource(value.string.toString(), mAssets.getResourceDirectory());
        if (data == null) throw new NotFoundException("Missing XML " + value.string);
        try {
            CompiledXmlResourceParser.Template built = CompiledXmlResourceParser.parseTemplate(data);
            synchronized (mXmlTemplates) {
                mXmlTemplates.put(id, built);
            }
            return new CompiledXmlResourceParser(built);
        } catch (org.xmlpull.v1.XmlPullParserException e) {
            throw new NotFoundException("Invalid XML " + value.string + ": " + e.getMessage());
        }
    }

    public XmlResourceParser getLayout(int id) throws NotFoundException {
        return getXml(id);
    }

    public XmlResourceParser getAnimation(int id) throws NotFoundException {
        return getXml(id);
    }

    public Theme newTheme() { return new Theme(this); }
    public Theme getDefaultTheme() { return mTheme; }

    public TypedArray obtainAttributes(AttributeSet set, int[] attrs) {
        if (attrs == null) throw new NullPointerException();
        return resolveStyledAttributes(null, set, attrs, 0, 0);
    }

    /** Pre-resolved style bag sorted by ascending attribute ID. */
    private static final class StyleData {
        final int[] attrs;
        final TypedValue[] values;

        StyleData(int[] raw, Resources res) {
            int count = raw.length / 3;
            this.attrs = new int[count];
            this.values = new TypedValue[count];
            for (int i = 0; i < count; i++) {
                attrs[i] = raw[i * 3];
                TypedValue v = new TypedValue();
                v.type = raw[i * 3 + 1];
                v.data = raw[i * 3 + 2];
                v.resourceId = 0;
                v.assetCookie = 1;
                if (v.type == TypedValue.TYPE_STRING) {
                    v.string = res.getPoolString(v.data);
                }
                values[i] = v;
            }
        }

        int indexOf(int attr) {
            int lo = 0, hi = attrs.length - 1;
            while (lo <= hi) {
                int mid = (lo + hi) >>> 1;
                int key = attrs[mid];
                if (key < attr) lo = mid + 1;
                else if (key > attr) hi = mid - 1;
                else return mid;
            }
            return -1;
        }
    }

    private StyleData styleData(int id) {
        synchronized (mStyleCache) {
            StyleData cached = mStyleCache.get(id);
            if (cached != null) return cached;
        }
        int[] data = nativeGetStyle(id, localeName(), mConfiguration,
                android.os.Build.VERSION.SDK_INT, mAssets.getResourceDirectory());
        if (data == null) return null;
        StyleData built = new StyleData(data, this);
        synchronized (mStyleCache) { mStyleCache.put(id, built); }
        return built;
    }

    private boolean styleValue(StyleData style, int attr, TypedValue out) {
        if (style == null) return false;
        int index = style.indexOf(attr);
        if (index < 0) return false;
        out.setTo(style.values[index]);
        return true;
    }

    private static boolean xmlValue(AttributeSet set, int attr, TypedValue out) {
        if (set instanceof CompiledXmlResourceParser) {
            CompiledXmlResourceParser parser = (CompiledXmlResourceParser) set;
            int index = parser.indexOfAttributeResource(attr);
            if (index < 0) return false;
            TypedValue typed = parser.getAttributeTypedValue(index);
            if (typed == null) return false;
            out.setTo(typed);
            return true;
        }
        for (int i = 0, n = set.getAttributeCount(); i < n; i++) {
            if (set.getAttributeNameResource(i) != attr) continue;
            int reference = set.getAttributeResourceValue(i, 0);
            if (reference != 0) {
                out.type = TypedValue.TYPE_REFERENCE;
                out.data = reference;
                return true;
            }
            String text = set.getAttributeValue(i);
            if (text == null) return false;
            out.string = text;
            out.type = TypedValue.TYPE_STRING;
            out.data = 0;
            return true;
        }
        return false;
    }

    TypedArray resolveStyledAttributes(Theme theme, AttributeSet set, int[] attrs,
            int defStyleAttr, int defStyleRes) {
        final int count = attrs.length;
        final TypedValue[] values = new TypedValue[count];
        int defStyle = defStyleRes;
        if (defStyleAttr != 0 && theme != null) {
            TypedValue style = theme.lookupAttribute(defStyleAttr);
            if (style != null && style.type == TypedValue.TYPE_REFERENCE) defStyle = style.data;
        }
        StyleData defBag = defStyle != 0 ? styleData(defStyle) : null;
        StyleData xmlBag = null;
        if (set != null) {
            int xmlStyle = set.getStyleAttribute();
            if (xmlStyle != 0) xmlBag = styleData(xmlStyle);
        }
        for (int i = 0; i < count; i++) {
            final int attr = attrs[i];
            TypedValue v = new TypedValue();
            boolean found = set != null && xmlValue(set, attr, v);
            if (!found) found = styleValue(xmlBag, attr, v);
            if (!found) found = styleValue(defBag, attr, v);
            if (!found && theme != null) {
                TypedValue fromTheme = theme.lookupAttribute(attr);
                if (fromTheme != null) { v.setTo(fromTheme); found = true; }
            }
            values[i] = found ? resolveStyled(theme, v) : v;
        }
        return new TypedArray(this, attrs, values, theme, set);
    }

    private TypedValue resolveStyled(Theme theme, TypedValue value) {
        TypedValue current = value;
        for (int depth = 0; depth < 32; depth++) {
            if (current.type == TypedValue.TYPE_ATTRIBUTE) {
                TypedValue next = theme != null ? theme.lookupAttribute(current.data) : null;
                if (next == null) return nullValue();
                current = next;
                continue;
            }
            if (current.type == TypedValue.TYPE_REFERENCE) {
                if (current.data == 0) return nullValue();
                TypedValue resolved = new TypedValue();
                if (!loadValue(current.data, resolved, true)) {
                    TypedValue kept = new TypedValue();
                    kept.setTo(current);
                    kept.resourceId = current.data;
                    return kept;
                }
                if (resolved.type == TypedValue.TYPE_ATTRIBUTE) { current = resolved; continue; }
                if (resolved.resourceId == 0) resolved.resourceId = current.data;
                return resolved;
            }
            return current;
        }
        return nullValue();
    }

    private static TypedValue nullValue() {
        TypedValue v = new TypedValue();
        v.type = TypedValue.TYPE_NULL;
        v.data = TypedValue.DATA_NULL_UNDEFINED;
        return v;
    }

    public TypedArray obtainTypedArray(int id) throws NotFoundException {
        TypedValue[] values = loadArrayValues(id);
        return new TypedArray(this, new int[values.length], values, mTheme, null);
    }

    public void updateConfiguration(Configuration config, DisplayMetrics metrics) {
        if (metrics != null) mMetrics.setTo(metrics);
        if (config != null) mConfiguration.setTo(config);
        else if (metrics != null) deriveConfiguration(mConfiguration, mMetrics);
        synchronized (mStyleCache) { mStyleCache.clear(); }
        synchronized (mPoolStrings) { mPoolStrings.clear(); }
        synchronized (mXmlTemplates) { mXmlTemplates.clear(); }
        synchronized (mColorStateListCache) { mColorStateListCache.clear(); }
        synchronized (mBitmapCache) { mBitmapCache.clear(); }
        mConfigurationRevision++;
    }

    private static void deriveConfiguration(Configuration out, DisplayMetrics metrics) {
        float density = metrics.density > 0.0f ? metrics.density : 1.0f;
        int widthDp = Math.max(1, Math.round(metrics.widthPixels / density));
        int heightDp = Math.max(1, Math.round(metrics.heightPixels / density));
        out.densityDpi = metrics.densityDpi > 0
                ? metrics.densityDpi : Math.round(density * 160.0f);
        out.screenWidthDp = widthDp;
        out.screenHeightDp = heightDp;
        out.smallestScreenWidthDp = Math.min(widthDp, heightDp);
        out.orientation = widthDp > heightDp
                ? Configuration.ORIENTATION_LANDSCAPE : Configuration.ORIENTATION_PORTRAIT;
        int longDp = Math.max(widthDp, heightDp), shortDp = Math.min(widthDp, heightDp);
        int size = longDp < 470 ? Configuration.SCREENLAYOUT_SIZE_SMALL
                : longDp >= 960 && shortDp >= 720 ? Configuration.SCREENLAYOUT_SIZE_XLARGE
                : longDp >= 640 && shortDp >= 480 ? Configuration.SCREENLAYOUT_SIZE_LARGE
                : Configuration.SCREENLAYOUT_SIZE_NORMAL;
        int longMode = longDp >= 470 && longDp * 3 / 5 >= shortDp - 1
                ? Configuration.SCREENLAYOUT_LONG_YES : Configuration.SCREENLAYOUT_LONG_NO;
        int direction = android.text.TextUtils.getLayoutDirectionFromLocale(out.locale) == 1
                ? Configuration.SCREENLAYOUT_LAYOUTDIR_RTL : Configuration.SCREENLAYOUT_LAYOUTDIR_LTR;
        out.screenLayout = (out.screenLayout & ~(Configuration.SCREENLAYOUT_SIZE_MASK
                | Configuration.SCREENLAYOUT_LONG_MASK | Configuration.SCREENLAYOUT_LAYOUTDIR_MASK
                | Configuration.SCREENLAYOUT_ROUND_MASK)) | size | longMode | direction
                | Configuration.SCREENLAYOUT_ROUND_NO;
    }

    public final void flushLayoutCache() {}

    public static final class Theme {
        private final Resources mResources;
        // Open-addressed primitive int[] -> TypedValue[] table with copy-on-write sharing
        // so Theme.setTo() is O(1) until modified.
        private int[] mKeys = new int[64];
        private TypedValue[] mValues = new TypedValue[64];
        private int mSize;
        private boolean mShared;
        private final java.util.ArrayList<Integer> appliedStyles = new java.util.ArrayList<>();
        private final java.util.ArrayList<Boolean> appliedForces = new java.util.ArrayList<>();
        private int configurationRevision;

        Theme() { this(null); }
        Theme(Resources resources) { mResources = resources; }
        public Resources getResources() { return mResources != null ? mResources : Resources.getSystem(); }

        private TypedValue getAttr(int key) {
            if (key == 0) return null;
            int[] keys = mKeys;
            TypedValue[] vals = mValues;
            int mask = keys.length - 1;
            int idx = (key * 0x9E3779B9) & mask;
            while (true) {
                int k = keys[idx];
                if (k == key) return vals[idx];
                if (k == 0) return null;
                idx = (idx + 1) & mask;
            }
        }

        private void unshare() {
            if (!mShared) return;
            mKeys = mKeys.clone();
            mValues = mValues.clone();
            mShared = false;
        }

        private void growTable() {
            int newCap = mKeys.length << 1;
            int[] nextKeys = new int[newCap];
            TypedValue[] nextVals = new TypedValue[newCap];
            int mask = newCap - 1;
            for (int i = 0; i < mKeys.length; i++) {
                int k = mKeys[i];
                if (k == 0) continue;
                int idx = (k * 0x9E3779B9) & mask;
                while (nextKeys[idx] != 0) idx = (idx + 1) & mask;
                nextKeys[idx] = k;
                nextVals[idx] = mValues[i];
            }
            mKeys = nextKeys;
            mValues = nextVals;
            mShared = false;
        }

        private void putAttr(int key, TypedValue val, boolean force) {
            if (key == 0) return;
            int mask = mKeys.length - 1;
            int idx = (key * 0x9E3779B9) & mask;
            while (true) {
                int k = mKeys[idx];
                if (k == key) {
                    TypedValue old = mValues[idx];
                    if (!force && old != null && old.type != TypedValue.TYPE_NULL) return;
                    if (mShared) {
                        unshare();
                    }
                    mValues[idx] = val;
                    return;
                }
                if (k == 0) {
                    if (mShared) {
                        unshare();
                    }
                    if ((mSize + 1) * 2 > mKeys.length) {
                        growTable();
                        mask = mKeys.length - 1;
                        idx = (key * 0x9E3779B9) & mask;
                        while (mKeys[idx] != 0) idx = (idx + 1) & mask;
                    }
                    mKeys[idx] = key;
                    mValues[idx] = val;
                    mSize++;
                    return;
                }
                idx = (idx + 1) & mask;
            }
        }

        private void clearAttrs() {
            if (mShared) {
                mKeys = new int[64];
                mValues = new TypedValue[64];
                mShared = false;
            } else {
                java.util.Arrays.fill(mKeys, 0);
                java.util.Arrays.fill(mValues, null);
            }
            mSize = 0;
        }

        private TypedValue resolveValue(TypedValue input, boolean resolveRefs) {
            if (input == null) return null;
            TypedValue value = new TypedValue();
            value.setTo(input);
            int[] visited = null;
            int visitedCount = 0;
            for (int depth = 0; depth < 64; depth++) {
                if (value.type == TypedValue.TYPE_ATTRIBUTE) {
                    if (visited == null) visited = new int[16];
                    for (int i = 0; i < visitedCount; i++) {
                        if (visited[i] == value.data) return null;
                    }
                    if (visitedCount == visited.length) {
                        int[] grown = new int[visited.length * 2];
                        System.arraycopy(visited, 0, grown, 0, visitedCount);
                        visited = grown;
                    }
                    visited[visitedCount++] = value.data;
                    TypedValue next = getAttr(value.data);
                    if (next == null) return null;
                    value.setTo(next);
                    continue;
                }
                if (value.type == TypedValue.TYPE_REFERENCE && value.data == 0) {
                    value.type = TypedValue.TYPE_NULL;
                    value.resourceId = 0;
                    return value;
                }
                if (resolveRefs && value.type == TypedValue.TYPE_REFERENCE) {
                    TypedValue resolved = new TypedValue();
                    if (getResources().loadValue(value.data, resolved, true)) {
                        value.setTo(resolved);
                        if (value.type == TypedValue.TYPE_ATTRIBUTE) continue;
                    } else {
                        value.resourceId = value.data;
                    }
                }
                return value;
            }
            return null;
        }

        public synchronized boolean resolveAttribute(int id, TypedValue output, boolean resolveRefs) {
            ensureCurrentConfiguration();
            if (output == null) throw new NullPointerException();
            TypedValue value = resolveValue(getAttr(id), resolveRefs);
            if (value == null) { output.setTo(new TypedValue()); return false; }
            output.setTo(value);
            return value.type != TypedValue.TYPE_NULL;
        }

        synchronized TypedValue lookupAttribute(int attr) {
            ensureCurrentConfiguration();
            TypedValue value = getAttr(attr);
            for (int depth = 0; value != null && value.type == TypedValue.TYPE_ATTRIBUTE; depth++) {
                if (depth >= 32) return null;
                value = getAttr(value.data);
            }
            return value;
        }

        public TypedArray obtainStyledAttributes(int[] attrs) {
            if (attrs == null) throw new NullPointerException();
            return getResources().resolveStyledAttributes(this, null, attrs, 0, 0);
        }

        public TypedArray obtainStyledAttributes(int resid, int[] attrs) {
            if (attrs == null) throw new NullPointerException();
            return getResources().resolveStyledAttributes(this, null, attrs, 0, resid);
        }

        public TypedArray obtainStyledAttributes(AttributeSet set, int[] attrs, int defStyleAttr, int defStyleRes) {
            if (attrs == null) throw new NullPointerException();
            return getResources().resolveStyledAttributes(this, set, attrs, defStyleAttr, defStyleRes);
        }

        public synchronized void applyStyle(int id, boolean force) {
            ensureCurrentConfiguration();
            if (applyStyleValues(id, force)) {
                appliedStyles.add(id);
                appliedForces.add(force);
            }
        }

        private boolean applyStyleValues(int id, boolean force) {
            Resources resources = getResources();
            StyleData style = resources.styleData(id);
            if (style == null) {
                android.util.Log.w("Resources", "Missing style 0x" + Integer.toHexString(id));
                return false;
            }
            int[] attrs = style.attrs;
            TypedValue[] vals = style.values;
            for (int i = 0; i < attrs.length; i++) {
                putAttr(attrs[i], vals[i], force);
            }
            return true;
        }

        private void ensureCurrentConfiguration() {
            int revision = getResources().mConfigurationRevision;
            if (configurationRevision == revision) return;
            clearAttrs();
            for (int i = 0; i < appliedStyles.size(); i++) {
                applyStyleValues(appliedStyles.get(i), appliedForces.get(i));
            }
            configurationRevision = revision;
        }

        public void setTo(Theme other) {
            if (other == null) throw new NullPointerException();
            if (other == this) return;
            int[] snapKeys;
            TypedValue[] snapValues;
            int snapSize;
            java.util.ArrayList<Integer> styles;
            java.util.ArrayList<Boolean> forces;
            int rev;
            synchronized (other) {
                other.ensureCurrentConfiguration();
                other.mShared = true;
                snapKeys = other.mKeys;
                snapValues = other.mValues;
                snapSize = other.mSize;
                styles = new java.util.ArrayList<>(other.appliedStyles);
                forces = new java.util.ArrayList<>(other.appliedForces);
                rev = other.configurationRevision;
            }
            synchronized (this) {
                mKeys = snapKeys;
                mValues = snapValues;
                mSize = snapSize;
                mShared = true;
                appliedStyles.clear();
                appliedStyles.addAll(styles);
                appliedForces.clear();
                appliedForces.addAll(forces);
                configurationRevision = rev;
            }
        }

        public android.graphics.drawable.Drawable getDrawable(int id) {
            return getResources().getDrawable(id, this);
        }

        public int getChangingConfigurations() { return 0; }
        public void dump(int priority, String tag, String prefix) {}

        public synchronized void rebase() {
            configurationRevision = getResources().mConfigurationRevision - 1;
            ensureCurrentConfiguration();
        }

        public String toString() { return "Resources$Theme{attributes=" + mSize + "}"; }
    }

    public static class NotFoundException extends RuntimeException {
        public NotFoundException() { super(); }
        public NotFoundException(String name) { super(name); }
    }
}
