package android.view;

import android.graphics.Matrix;
import android.os.Bundle;
import android.os.LocaleList;
import android.view.autofill.AutofillId;
import android.view.autofill.AutofillValue;
import java.util.ArrayList;
import java.util.List;

/** Container for view hierarchy metadata supplied to autofill, assist, and content capture. */
public class ViewStructure {
    public static final String EXTRA_ACTIVE_CHILDREN_IDS = "android.view.ViewStructure.extra.ACTIVE_CHILDREN_IDS";
    public static final String EXTRA_FIRST_ACTIVE_POSITION = "android.view.ViewStructure.extra.FIRST_ACTIVE_POSITION";

    private AutofillId mAutofillId;
    private int mAutofillType;
    private String[] mAutofillHints;
    private AutofillValue mAutofillValue;
    private String mClassName;
    private CharSequence mText;
    private CharSequence mContentDescription;
    private CharSequence mHint;
    private Bundle mExtras;
    private final List<ViewStructure> mChildren = new ArrayList<ViewStructure>();

    public ViewStructure() {}

    public void setId(int id, String packageName, String typeName, String entryName) {}
    public void setDimens(int left, int top, int scrollX, int scrollY, int width, int height) {}
    public void setTransformation(Matrix matrix) {}
    public void setElevation(float elevation) {}
    public void setAlpha(float alpha) {}
    public void setVisibility(int visibility) {}
    public void setEnabled(boolean state) {}
    public void setClickable(boolean state) {}
    public void setLongClickable(boolean state) {}
    public void setContextClickable(boolean state) {}
    public void setFocusable(boolean state) {}
    public void setFocused(boolean state) {}
    public void setAccessibilityFocused(boolean state) {}
    public void setCheckable(boolean state) {}
    public void setChecked(boolean state) {}
    public void setSelected(boolean state) {}
    public void setActivated(boolean state) {}
    public void setOpaque(boolean opaque) {}
    public void setClassName(String className) { mClassName = className; }
    public String getClassName() { return mClassName; }
    public void setContentDescription(CharSequence contentDescription) { mContentDescription = contentDescription; }
    public CharSequence getContentDescription() { return mContentDescription; }
    public void setText(CharSequence text) { mText = text; }
    public void setText(CharSequence text, int selectionStart, int selectionEnd) { mText = text; }
    public CharSequence getText() { return mText; }
    public int getTextSelectionStart() { return -1; }
    public int getTextSelectionEnd() { return -1; }
    public void setTextStyle(float size, int fgColor, int bgColor, int style) {}
    public void setTextLines(int[] charOffsets, int[] baselines) {}
    public void setHint(CharSequence hint) { mHint = hint; }
    public CharSequence getHint() { return mHint; }

    public Bundle getExtras() {
        if (mExtras == null) mExtras = new Bundle();
        return mExtras;
    }

    public boolean hasExtras() { return mExtras != null && !mExtras.isEmpty(); }

    public void setChildCount(int num) {
        mChildren.clear();
        for (int i = 0; i < num; i++) mChildren.add(null);
    }

    public int addChildCount(int num) {
        int start = mChildren.size();
        for (int i = 0; i < num; i++) mChildren.add(null);
        return start;
    }

    public int getChildCount() { return mChildren.size(); }

    public ViewStructure newChild(int index) {
        ViewStructure child = new ViewStructure();
        while (mChildren.size() <= index) mChildren.add(null);
        mChildren.set(index, child);
        return child;
    }

    public ViewStructure asyncNewChild(int index) { return newChild(index); }
    public void asyncCommit() {}

    public AutofillId getAutofillId() { return mAutofillId; }
    public void setAutofillId(AutofillId id) { mAutofillId = id; }
    public void setAutofillId(AutofillId parentId, int virtualId) {
        mAutofillId = parentId != null ? new AutofillId(parentId, virtualId) : new AutofillId(virtualId);
    }

    public void setAutofillType(int type) { mAutofillType = type; }
    public int getAutofillType() { return mAutofillType; }
    public void setAutofillHints(String[] hints) { mAutofillHints = hints; }
    public String[] getAutofillHints() { return mAutofillHints; }
    public void setAutofillValue(AutofillValue value) { mAutofillValue = value; }
    public AutofillValue getAutofillValue() { return mAutofillValue; }
    public void setAutofillOptions(CharSequence[] options) {}
    public void setInputType(int inputType) {}
    public void setDataIsSensitive(boolean sensitive) {}
    public void setMinTextEms(int minEms) {}
    public void setMaxTextEms(int maxEms) {}
    public void setMaxTextLength(int maxLength) {}
    public void setLocaleList(LocaleList localeList) {}
    public void setWebDomain(String domain) {}
    public void setImportantForAutofill(int mode) {}
    public void setHtmlInfo(HtmlInfo htmlInfo) {}
    public HtmlInfo.Builder newHtmlInfoBuilder(String tagName) { return new HtmlInfo.Builder(tagName); }

    public abstract static class HtmlInfo {
        public abstract String getTag();
        public abstract List<android.util.Pair<String, String>> getAttributes();

        public static class Builder {
            private final String mTag;
            private final List<android.util.Pair<String, String>> mAttrs =
                    new ArrayList<android.util.Pair<String, String>>();

            public Builder(String tagName) { mTag = tagName; }

            public Builder addAttribute(String name, String value) {
                mAttrs.add(new android.util.Pair<String, String>(name, value));
                return this;
            }

            public HtmlInfo build() {
                final String tag = mTag;
                final List<android.util.Pair<String, String>> attrs =
                        new ArrayList<android.util.Pair<String, String>>(mAttrs);
                return new HtmlInfo() {
                    @Override public String getTag() { return tag; }
                    @Override public List<android.util.Pair<String, String>> getAttributes() { return attrs; }
                };
            }
        }
    }
}
