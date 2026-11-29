package android.text.style;

import android.os.LocaleList;
import android.os.Parcel;
import android.text.ParcelableSpan;
import android.text.TextPaint;
import java.util.Locale;

/** Sets the locale used to draw and measure the text it covers. */
public class LocaleSpan extends MetricAffectingSpan implements ParcelableSpan {
    private final LocaleList mLocales;

    public LocaleSpan(Locale locale) {
        mLocales = locale == null ? new LocaleList() : new LocaleList(locale);
    }

    public LocaleSpan(LocaleList locales) {
        if (locales == null) throw new NullPointerException("locales is null");
        mLocales = locales;
    }

    public LocaleSpan(Parcel source) {
        mLocales = LocaleList.forLanguageTags(source.readString());
    }

    @Override
    public int getSpanTypeId() {
        return 23;
    }

    @Override
    public int describeContents() {
        return 0;
    }

    @Override
    public void writeToParcel(Parcel dest, int flags) {
        dest.writeString(mLocales.toLanguageTags());
    }

    public Locale getLocale() {
        return mLocales.isEmpty() ? null : mLocales.get(0);
    }

    public LocaleList getLocales() {
        return mLocales;
    }

    @Override
    public void updateDrawState(TextPaint ds) {
        ds.setTextLocales(mLocales);
    }

    @Override
    public void updateMeasureState(TextPaint paint) {
        paint.setTextLocales(mLocales);
    }
}
