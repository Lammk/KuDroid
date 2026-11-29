package android.widget;

import android.content.Context;
import android.database.DataSetObserver;
import android.graphics.Rect;
import android.graphics.drawable.Drawable;
import android.util.AttributeSet;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;

/** Anchored dropdown list backed by PopupWindow and ListView. */
public class ListPopupWindow {
    public static final int POSITION_PROMPT_ABOVE = 0;
    public static final int POSITION_PROMPT_BELOW = 1;
    public static final int MATCH_PARENT = ViewGroup.LayoutParams.MATCH_PARENT;
    public static final int WRAP_CONTENT = ViewGroup.LayoutParams.WRAP_CONTENT;
    public static final int INPUT_METHOD_FROM_FOCUSABLE = PopupWindow.INPUT_METHOD_FROM_FOCUSABLE;
    public static final int INPUT_METHOD_NEEDED = PopupWindow.INPUT_METHOD_NEEDED;
    public static final int INPUT_METHOD_NOT_NEEDED = PopupWindow.INPUT_METHOD_NOT_NEEDED;

    private final Context mContext;
    private final PopupWindow mPopup;
    private ListAdapter mAdapter;
    private ListView mDropDownList;
    private View mDropDownAnchorView;
    private int mDropDownHeight = WRAP_CONTENT;
    private int mDropDownWidth = WRAP_CONTENT;
    private int mDropDownHorizontalOffset;
    private int mDropDownVerticalOffset;
    private int mDropDownGravity = Gravity.NO_GRAVITY;
    private boolean mModal;
    private int mPromptPosition = POSITION_PROMPT_ABOVE;
    private Drawable mDropDownListHighlight;
    private AdapterView.OnItemClickListener mItemClickListener;
    private AdapterView.OnItemSelectedListener mItemSelectedListener;
    private DataSetObserver mObserver;

    public ListPopupWindow(Context context) {
        this(context, null, 0, 0);
    }

    public ListPopupWindow(Context context, AttributeSet attrs) {
        this(context, attrs, 0, 0);
    }

    public ListPopupWindow(Context context, AttributeSet attrs, int defStyleAttr) {
        this(context, attrs, defStyleAttr, 0);
    }

    public ListPopupWindow(Context context, AttributeSet attrs, int defStyleAttr, int defStyleRes) {
        mContext = context;
        mPopup = new PopupWindow(context, attrs, defStyleAttr, defStyleRes);
        mPopup.setInputMethodMode(PopupWindow.INPUT_METHOD_NEEDED);
        mPopup.setOutsideTouchable(true);
    }

    public void setAdapter(ListAdapter adapter) {
        if (mObserver == null) {
            mObserver = new DataSetObserver() {
                @Override public void onChanged() {
                    if (isShowing()) show();
                }
                @Override public void onInvalidated() {
                    dismiss();
                }
            };
        } else if (mAdapter != null) {
            mAdapter.unregisterDataSetObserver(mObserver);
        }
        mAdapter = adapter;
        if (mAdapter != null) {
            mAdapter.registerDataSetObserver(mObserver);
        }
        if (mDropDownList != null) {
            mDropDownList.setAdapter(mAdapter);
        }
    }

    public void setPromptPosition(int position) { mPromptPosition = position; }
    public int getPromptPosition() { return mPromptPosition; }

    public void setModal(boolean modal) {
        mModal = modal;
        mPopup.setFocusable(modal);
    }

    public boolean isModal() { return mModal; }

    public Drawable getBackground() { return mPopup.getBackground(); }
    public void setBackgroundDrawable(Drawable d) { mPopup.setBackgroundDrawable(d); }

    public void setAnimationStyle(int animationStyle) { mPopup.setAnimationStyle(animationStyle); }
    public int getAnimationStyle() { return mPopup.getAnimationStyle(); }

    public View getAnchorView() { return mDropDownAnchorView; }
    public void setAnchorView(View anchor) { mDropDownAnchorView = anchor; }

    public int getHorizontalOffset() { return mDropDownHorizontalOffset; }
    public void setHorizontalOffset(int offset) { mDropDownHorizontalOffset = offset; }

    public int getVerticalOffset() { return mDropDownVerticalOffset; }
    public void setVerticalOffset(int offset) { mDropDownVerticalOffset = offset; }

    public void setEpicenterBounds(Rect bounds) {}
    public Rect getEpicenterBounds() { return null; }

    public void setDropDownGravity(int gravity) { mDropDownGravity = gravity; }

    public int getWidth() { return mDropDownWidth; }
    public void setWidth(int width) { mDropDownWidth = width; }

    public void setContentWidth(int width) {
        Drawable popupBg = mPopup.getBackground();
        if (popupBg != null) {
            Rect pad = new Rect();
            popupBg.getPadding(pad);
            mDropDownWidth = pad.left + pad.right + width;
        } else {
            setWidth(width);
        }
    }

    public int getHeight() { return mDropDownHeight; }
    public void setHeight(int height) { mDropDownHeight = height; }

    public void setWindowLayoutType(int layoutType) { mPopup.setWindowLayoutType(layoutType); }

    public void setOnItemClickListener(AdapterView.OnItemClickListener clickListener) {
        mItemClickListener = clickListener;
        if (mDropDownList != null) mDropDownList.setOnItemClickListener(clickListener);
    }

    public void setOnItemSelectedListener(AdapterView.OnItemSelectedListener selectedListener) {
        mItemSelectedListener = selectedListener;
        if (mDropDownList != null) mDropDownList.setOnItemSelectedListener(selectedListener);
    }

    public void setPromptView(View prompt) {}
    public void postShow() {
        if (mDropDownAnchorView != null) {
            mDropDownAnchorView.post(new Runnable() {
                @Override public void run() { show(); }
            });
        }
    }

    private int buildDropDown() {
        if (mDropDownList == null) {
            mDropDownList = new ListView(mContext);
            mDropDownList.setAdapter(mAdapter);
            mDropDownList.setFocusable(true);
            mDropDownList.setFocusableInTouchMode(true);
            if (mDropDownListHighlight != null) {
                mDropDownList.setSelector(mDropDownListHighlight);
            }
            if (mItemClickListener != null) {
                mDropDownList.setOnItemClickListener(mItemClickListener);
            }
            if (mItemSelectedListener != null) {
                mDropDownList.setOnItemSelectedListener(mItemSelectedListener);
            }
            mPopup.setContentView(mDropDownList);
        }
        int maxH = mPopup.getMaxAvailableHeight(mDropDownAnchorView, mDropDownVerticalOffset);
        if (mDropDownHeight == MATCH_PARENT) return maxH;
        if (mAdapter == null || mAdapter.getCount() == 0) return 0;
        float dp = mContext != null ? mContext.getResources().getDisplayMetrics().density : 2f;
        if (dp <= 0f) dp = 2f;
        int rowEst = Math.round(48f * dp);
        return Math.min(maxH, mAdapter.getCount() * rowEst);
    }

    public void show() {
        int height = buildDropDown();
        int widthSpec;
        if (mDropDownWidth == MATCH_PARENT) {
            widthSpec = MATCH_PARENT;
        } else if (mDropDownWidth == WRAP_CONTENT) {
            widthSpec = mDropDownAnchorView != null && mDropDownAnchorView.getWidth() > 0
                    ? mDropDownAnchorView.getWidth()
                    : Math.round(196f * Math.max(1f, mContext.getResources().getDisplayMetrics().density));
        } else {
            widthSpec = mDropDownWidth;
        }
        int heightSpec = mDropDownHeight == MATCH_PARENT ? MATCH_PARENT
                : (mDropDownHeight == WRAP_CONTENT ? height : mDropDownHeight);

        mPopup.setOutsideTouchable(true);
        if (mPopup.isShowing()) {
            if (mDropDownAnchorView != null) {
                mPopup.update(mDropDownAnchorView, mDropDownHorizontalOffset,
                        mDropDownVerticalOffset, widthSpec, heightSpec);
            }
        } else {
            mPopup.setWidth(widthSpec);
            mPopup.setHeight(heightSpec);
            if (mDropDownAnchorView != null) {
                mPopup.showAsDropDown(mDropDownAnchorView,
                        mDropDownHorizontalOffset, mDropDownVerticalOffset, mDropDownGravity);
            }
        }
    }

    public void dismiss() {
        mPopup.dismiss();
        mPopup.setContentView(null);
        mDropDownList = null;
    }

    public void setOnDismissListener(PopupWindow.OnDismissListener listener) {
        mPopup.setOnDismissListener(listener);
    }

    public void setInputMethodMode(int mode) { mPopup.setInputMethodMode(mode); }
    public int getInputMethodMode() { return mPopup.getInputMethodMode(); }

    public void setSelection(int position) {
        if (isShowing() && mDropDownList != null) {
            mDropDownList.setSelection(position);
        }
    }

    public void clearListSelection() {
        if (mDropDownList != null) {
            mDropDownList.clearChoices();
        }
    }

    public boolean isShowing() { return mPopup.isShowing(); }

    public boolean isInputMethodNotNeeded() {
        return mPopup.getInputMethodMode() == INPUT_METHOD_NOT_NEEDED;
    }

    public boolean performItemClick(int position) {
        if (isShowing() && mDropDownList != null) {
            View child = mDropDownList.getChildAt(position - mDropDownList.getFirstVisiblePosition());
            ListAdapter adapter = mDropDownList.getAdapter();
            return mDropDownList.performItemClick(child, position,
                    adapter != null ? adapter.getItemId(position) : 0L);
        }
        return false;
    }

    public Object getSelectedItem() {
        return isShowing() && mDropDownList != null ? mDropDownList.getSelectedItem() : null;
    }

    public int getSelectedItemPosition() {
        return isShowing() && mDropDownList != null
                ? mDropDownList.getSelectedItemPosition() : AdapterView.INVALID_POSITION;
    }

    public long getSelectedItemId() {
        return isShowing() && mDropDownList != null
                ? mDropDownList.getSelectedItemId() : AdapterView.INVALID_ROW_ID;
    }

    public View getSelectedView() {
        return isShowing() && mDropDownList != null ? mDropDownList.getSelectedView() : null;
    }

    public ListView getListView() { return mDropDownList; }

    public void setListSelector(Drawable selector) { mDropDownListHighlight = selector; }
}
