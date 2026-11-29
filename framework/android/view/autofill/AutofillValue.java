package android.view.autofill;

import android.os.Parcel;
import android.os.Parcelable;
import android.view.View;

/** Typed value exchanged between views and the autofill service. */
public final class AutofillValue implements Parcelable {
    private final int mType;
    private final Object mValue;

    private AutofillValue(int type, Object value) {
        mType = type;
        mValue = value;
    }

    private AutofillValue(Parcel parcel) {
        mType = parcel.readInt();
        switch (mType) {
            case View.AUTOFILL_TYPE_TEXT:
                mValue = parcel.readString();
                break;
            case View.AUTOFILL_TYPE_TOGGLE:
                mValue = Boolean.valueOf(parcel.readInt() != 0);
                break;
            case View.AUTOFILL_TYPE_LIST:
                mValue = Integer.valueOf(parcel.readInt());
                break;
            case View.AUTOFILL_TYPE_DATE:
                mValue = Long.valueOf(parcel.readLong());
                break;
            default:
                mValue = null;
                break;
        }
    }

    public static AutofillValue forText(CharSequence value) {
        return value == null ? null : new AutofillValue(View.AUTOFILL_TYPE_TEXT, value);
    }

    public static AutofillValue forToggle(boolean value) {
        return new AutofillValue(View.AUTOFILL_TYPE_TOGGLE, Boolean.valueOf(value));
    }

    public static AutofillValue forList(int value) {
        return new AutofillValue(View.AUTOFILL_TYPE_LIST, Integer.valueOf(value));
    }

    public static AutofillValue forDate(long value) {
        return new AutofillValue(View.AUTOFILL_TYPE_DATE, Long.valueOf(value));
    }

    public boolean isText() { return mType == View.AUTOFILL_TYPE_TEXT; }
    public boolean isToggle() { return mType == View.AUTOFILL_TYPE_TOGGLE; }
    public boolean isList() { return mType == View.AUTOFILL_TYPE_LIST; }
    public boolean isDate() { return mType == View.AUTOFILL_TYPE_DATE; }

    public CharSequence getTextValue() {
        if (!isText()) throw new IllegalStateException("value must be a text value, not type=" + mType);
        return (CharSequence) mValue;
    }

    public boolean getToggleValue() {
        if (!isToggle()) throw new IllegalStateException("value must be a toggle value, not type=" + mType);
        return ((Boolean) mValue).booleanValue();
    }

    public int getListValue() {
        if (!isList()) throw new IllegalStateException("value must be a list value, not type=" + mType);
        return ((Integer) mValue).intValue();
    }

    public long getDateValue() {
        if (!isDate()) throw new IllegalStateException("value must be a date value, not type=" + mType);
        return ((Long) mValue).longValue();
    }

    @Override
    public int hashCode() {
        return 31 * mType + (mValue != null ? mValue.hashCode() : 0);
    }

    @Override
    public boolean equals(Object obj) {
        if (this == obj) return true;
        if (!(obj instanceof AutofillValue)) return false;
        AutofillValue other = (AutofillValue) obj;
        if (mType != other.mType) return false;
        if (mValue == null) return other.mValue == null;
        if (isText()) return mValue.toString().equals(other.mValue.toString());
        return mValue.equals(other.mValue);
    }

    @Override
    public String toString() {
        return "[type=" + mType + "]";
    }

    @Override
    public int describeContents() { return 0; }

    @Override
    public void writeToParcel(Parcel parcel, int flags) {
        parcel.writeInt(mType);
        switch (mType) {
            case View.AUTOFILL_TYPE_TEXT:
                parcel.writeString(mValue != null ? mValue.toString() : null);
                break;
            case View.AUTOFILL_TYPE_TOGGLE:
                parcel.writeInt(((Boolean) mValue).booleanValue() ? 1 : 0);
                break;
            case View.AUTOFILL_TYPE_LIST:
                parcel.writeInt(((Integer) mValue).intValue());
                break;
            case View.AUTOFILL_TYPE_DATE:
                parcel.writeLong(((Long) mValue).longValue());
                break;
            default:
                break;
        }
    }

    public static final Parcelable.Creator<AutofillValue> CREATOR = new Parcelable.Creator<AutofillValue>() {
        @Override
        public AutofillValue createFromParcel(Parcel source) {
            return new AutofillValue(source);
        }

        @Override
        public AutofillValue[] newArray(int size) {
            return new AutofillValue[size];
        }
    };
}
