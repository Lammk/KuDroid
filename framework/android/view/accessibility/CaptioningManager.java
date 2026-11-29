package android.view.accessibility;

import android.graphics.Typeface;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/** System closed-captioning preferences manager. */
public class CaptioningManager {
    private final List<CaptioningChangeListener> mListeners = new ArrayList<CaptioningChangeListener>();

    public CaptioningManager() {}

    public boolean isEnabled() { return false; }
    public Locale getLocale() { return null; }
    public float getFontScale() { return 1.0f; }
    public CaptionStyle getUserStyle() { return CaptionStyle.DEFAULT; }

    public void addCaptioningChangeListener(CaptioningChangeListener listener) {
        if (listener == null) return;
        synchronized (mListeners) {
            if (!mListeners.contains(listener)) mListeners.add(listener);
        }
    }

    public void removeCaptioningChangeListener(CaptioningChangeListener listener) {
        synchronized (mListeners) {
            mListeners.remove(listener);
        }
    }

    public abstract static class CaptioningChangeListener {
        public void onEnabledChanged(boolean enabled) {}
        public void onUserStyleChanged(CaptionStyle userStyle) {}
        public void onLocaleChanged(Locale locale) {}
        public void onFontScaleChanged(float fontScale) {}
    }

    public static final class CaptionStyle {
        public static final int EDGE_TYPE_UNSPECIFIED = -1;
        public static final int EDGE_TYPE_NONE = 0;
        public static final int EDGE_TYPE_OUTLINE = 1;
        public static final int EDGE_TYPE_DROP_SHADOW = 2;
        public static final int EDGE_TYPE_RAISED = 3;
        public static final int EDGE_TYPE_DEPRESSED = 4;

        public static final CaptionStyle DEFAULT = new CaptionStyle(
                0xFFFFFFFF, 0xFF000000, EDGE_TYPE_NONE, 0xFF000000, 0x00000000, null);

        public final int foregroundColor;
        public final int backgroundColor;
        public final int edgeType;
        public final int edgeColor;
        public final int windowColor;
        private final Typeface mTypeface;

        public CaptionStyle(int foregroundColor, int backgroundColor, int edgeType,
                int edgeColor, int windowColor, Typeface typeface) {
            this.foregroundColor = foregroundColor;
            this.backgroundColor = backgroundColor;
            this.edgeType = edgeType;
            this.edgeColor = edgeColor;
            this.windowColor = windowColor;
            this.mTypeface = typeface;
        }

        public boolean hasBackgroundColor() { return backgroundColor != 0; }
        public boolean hasForegroundColor() { return foregroundColor != 0; }
        public boolean hasEdgeType() { return edgeType != EDGE_TYPE_UNSPECIFIED; }
        public boolean hasEdgeColor() { return edgeColor != 0; }
        public boolean hasWindowColor() { return windowColor != 0; }
        public Typeface getTypeface() { return mTypeface; }
    }
}
