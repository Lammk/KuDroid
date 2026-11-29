package android.widget;

import android.content.Context;
import android.database.DataSetObserver;
import android.graphics.drawable.Drawable;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;

/** Vertical adapter-backed list view with scrolling and item selection. */
public class ListView extends AdapterView<ListAdapter> {
    public static final int CHOICE_MODE_NONE = 0;
    public static final int CHOICE_MODE_SINGLE = 1;
    public static final int CHOICE_MODE_MULTIPLE = 2;

    private ListAdapter mAdapter;
    private DataSetObserver mDataSetObserver;
    private Drawable mSelector;
    private Drawable mDivider;
    private int mDividerHeight;
    private int mSelectedPosition = INVALID_POSITION;
    private int mChoiceMode = CHOICE_MODE_NONE;
    private int mContentHeight;
    private float mDownX;
    private float mDownY;
    private float mLastY;
    private boolean mDragging;

    public ListView(Context context) { this(context, null); }
    public ListView(Context context, android.util.AttributeSet attrs) { this(context, attrs, 0); }
    public ListView(Context context, android.util.AttributeSet attrs, int defStyleAttr) {
        this(context, attrs, defStyleAttr, 0);
    }
    public ListView(Context context, android.util.AttributeSet attrs, int defStyleAttr,
            int defStyleRes) {
        super(context, attrs, defStyleAttr, defStyleRes);
    }

    @Override
    public ListAdapter getAdapter() { return mAdapter; }

    @Override
    public void setAdapter(ListAdapter adapter) {
        if (mAdapter != null && mDataSetObserver != null) {
            mAdapter.unregisterDataSetObserver(mDataSetObserver);
        }
        mAdapter = adapter;
        mSelectedPosition = INVALID_POSITION;
        scrollTo(0, 0);
        if (mAdapter != null) {
            if (mDataSetObserver == null) {
                mDataSetObserver = new DataSetObserver() {
                    @Override public void onChanged() { rebuildChildren(); }
                    @Override public void onInvalidated() {
                        removeAllViews();
                        requestLayout();
                        invalidate();
                    }
                };
            }
            mAdapter.registerDataSetObserver(mDataSetObserver);
        }
        rebuildChildren();
    }

    private void rebuildChildren() {
        removeAllViews();
        if (mAdapter != null) {
            int count = Math.min(200, mAdapter.getCount());
            for (int i = 0; i < count; i++) {
                View itemView = mAdapter.getView(i, null, this);
                if (itemView != null) {
                    if (itemView.getLayoutParams() == null) {
                        itemView.setLayoutParams(new LayoutParams(
                                LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT));
                    }
                    addView(itemView);
                }
            }
        }
        requestLayout();
        invalidate();
    }

    public void setSelector(Drawable sel) {
        mSelector = sel;
        invalidate();
    }

    public void setSelector(int resID) {
        if (getContext() != null && resID != 0) {
            setSelector(getContext().getDrawable(resID));
        }
    }

    public Drawable getSelector() { return mSelector; }

    public Drawable getDivider() { return mDivider; }

    public void setDivider(Drawable divider) {
        mDivider = divider;
        mDividerHeight = divider != null ? Math.max(0, divider.getIntrinsicHeight()) : 0;
        requestLayout();
        invalidate();
    }

    public int getDividerHeight() { return mDividerHeight; }

    public void setDividerHeight(int height) {
        mDividerHeight = Math.max(0, height);
        requestLayout();
        invalidate();
    }

    public void setChoiceMode(int choiceMode) { mChoiceMode = choiceMode; }
    public int getChoiceMode() { return mChoiceMode; }

    public void clearChoices() {
        mSelectedPosition = INVALID_POSITION;
        invalidate();
    }

    public int getFirstVisiblePosition() {
        int scrollY = getScrollY();
        int count = getChildCount();
        for (int i = 0; i < count; i++) {
            View child = getChildAt(i);
            if (child.getBottom() > scrollY) return i;
        }
        return 0;
    }

    public int getLastVisiblePosition() {
        int bottomEdge = getScrollY() + getHeight();
        int count = getChildCount();
        int last = Math.max(0, count - 1);
        for (int i = 0; i < count; i++) {
            View child = getChildAt(i);
            if (child.getTop() < bottomEdge) last = i;
        }
        return last;
    }

    @Override
    public View getSelectedView() {
        return (mSelectedPosition >= 0 && mSelectedPosition < getChildCount())
                ? getChildAt(mSelectedPosition) : null;
    }

    @Override
    public void setSelection(int position) {
        mSelectedPosition = position;
        if (position >= 0 && position < getChildCount()) {
            View child = getChildAt(position);
            int maxScroll = Math.max(0, mContentHeight - getHeight());
            scrollTo(0, Math.max(0, Math.min(maxScroll, child.getTop())));
        }
        invalidate();
    }

    @Override
    public int getSelectedItemPosition() { return mSelectedPosition; }

    @Override
    public long getSelectedItemId() {
        return (mAdapter != null && mSelectedPosition >= 0 && mSelectedPosition < mAdapter.getCount())
                ? mAdapter.getItemId(mSelectedPosition) : INVALID_ROW_ID;
    }

    @Override
    protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
        int widthMode = MeasureSpec.getMode(widthMeasureSpec);
        int widthSize = MeasureSpec.getSize(widthMeasureSpec);
        int heightMode = MeasureSpec.getMode(heightMeasureSpec);
        int heightSize = MeasureSpec.getSize(heightMeasureSpec);

        int padH = getPaddingLeft() + getPaddingRight();
        int padV = getPaddingTop() + getPaddingBottom();
        int childWidth = Math.max(0, widthSize - padH);
        int totalHeight = padV;
        int maxWidth = 0;

        int count = getChildCount();
        for (int i = 0; i < count; i++) {
            View child = getChildAt(i);
            if (child.getVisibility() == GONE) continue;
            LayoutParams lp = child.getLayoutParams();
            int cwSpec = getChildMeasureSpec(
                    MeasureSpec.makeMeasureSpec(childWidth, widthMode == MeasureSpec.UNSPECIFIED
                            ? MeasureSpec.UNSPECIFIED : MeasureSpec.EXACTLY),
                    0, lp != null ? lp.width : LayoutParams.MATCH_PARENT);
            int chSpec = lp != null && lp.height > 0
                    ? MeasureSpec.makeMeasureSpec(lp.height, MeasureSpec.EXACTLY)
                    : MeasureSpec.makeMeasureSpec(0, MeasureSpec.UNSPECIFIED);
            child.measure(cwSpec, chSpec);
            totalHeight += child.getMeasuredHeight();
            if (i > 0) totalHeight += mDividerHeight;
            if (child.getMeasuredWidth() > maxWidth) maxWidth = child.getMeasuredWidth();
        }
        mContentHeight = totalHeight;
        int finalW = resolveSizeAndState(Math.max(maxWidth + padH, getSuggestedMinimumWidth()), widthMeasureSpec, 0);
        int desiredH = Math.max(totalHeight, getSuggestedMinimumHeight());
        int finalH = heightMode == MeasureSpec.AT_MOST
                ? Math.min(heightSize, desiredH)
                : resolveSizeAndState(desiredH, heightMeasureSpec, 0);
        setMeasuredDimension(finalW, finalH);
    }

    @Override
    protected void onLayout(boolean changed, int l, int t, int r, int b) {
        int left = getPaddingLeft();
        int right = Math.max(left, (r - l) - getPaddingRight());
        int y = getPaddingTop();
        int count = getChildCount();
        for (int i = 0; i < count; i++) {
            View child = getChildAt(i);
            if (child.getVisibility() == GONE) continue;
            int h = child.getMeasuredHeight();
            child.layout(left, y, right, y + h);
            y += h + mDividerHeight;
        }
        mContentHeight = y + getPaddingBottom();
    }

    @Override
    public boolean dispatchTouchEvent(MotionEvent ev) {
        if (ev == null) return false;
        int action = ev.getActionMasked();
        float x = ev.getX();
        float y = ev.getY();
        if (action == MotionEvent.ACTION_DOWN) {
            mDownX = x;
            mDownY = y;
            mLastY = y;
            mDragging = false;
            super.dispatchTouchEvent(ev);
            return true;
        }
        if (action == MotionEvent.ACTION_MOVE) {
            float dy = mLastY - y;
            if (!mDragging && Math.abs(y - mDownY) > 12f) {
                mDragging = true;
                MotionEvent cancel = MotionEvent.obtain(ev);
                cancel.setAction(MotionEvent.ACTION_CANCEL);
                super.dispatchTouchEvent(cancel);
                cancel.recycle();
            }
            if (mDragging) {
                int maxScroll = Math.max(0, mContentHeight - getHeight());
                int nextY = Math.max(0, Math.min(maxScroll, getScrollY() + Math.round(dy)));
                mLastY = y;
                if (nextY != getScrollY()) {
                    scrollTo(0, nextY);
                    invalidate();
                }
                return true;
            }
        }
        if (action == MotionEvent.ACTION_UP && !mDragging) {
            boolean childHandled = super.dispatchTouchEvent(ev);
            if (!childHandled && Math.abs(x - mDownX) <= 24f && Math.abs(y - mDownY) <= 24f) {
                int contentY = Math.round(y) + getScrollY();
                int count = getChildCount();
                for (int i = 0; i < count; i++) {
                    View child = getChildAt(i);
                    if (child.getVisibility() != VISIBLE) continue;
                    if (contentY >= child.getTop() && contentY < child.getBottom()) {
                        mSelectedPosition = i;
                        long id = mAdapter != null && i < mAdapter.getCount()
                                ? mAdapter.getItemId(i) : i;
                        performItemClick(child, i, id);
                        invalidate();
                        return true;
                    }
                }
            }
            return true;
        }
        if (action == MotionEvent.ACTION_CANCEL) {
            mDragging = false;
        }
        return super.dispatchTouchEvent(ev);
    }
}
