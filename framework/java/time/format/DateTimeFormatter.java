package java.time.format;

import java.text.DateFormatSymbols;
import java.time.DateTimeException;
import java.time.DayOfWeek;
import java.time.Instant;
import java.time.LocalDate;
import java.time.LocalDateTime;
import java.time.LocalTime;
import java.time.ZoneId;
import java.time.ZoneOffset;
import java.time.ZonedDateTime;
import java.time.temporal.TemporalAccessor;
import java.util.Locale;

public final class DateTimeFormatter {
    public static final DateTimeFormatter ISO_LOCAL_DATE = ofPattern("yyyy-MM-dd", Locale.US);
    public static final DateTimeFormatter ISO_LOCAL_TIME = ofPattern("HH:mm:ss", Locale.US);
    public static final DateTimeFormatter ISO_LOCAL_DATE_TIME = ofPattern("yyyy-MM-dd'T'HH:mm:ss", Locale.US);
    public static final DateTimeFormatter ISO_OFFSET_DATE_TIME = ofPattern("yyyy-MM-dd'T'HH:mm:ssXXX", Locale.US);
    public static final DateTimeFormatter ISO_ZONED_DATE_TIME = ofPattern("yyyy-MM-dd'T'HH:mm:ssXXX", Locale.US);
    public static final DateTimeFormatter ISO_INSTANT = ofPattern("yyyy-MM-dd'T'HH:mm:ss'Z'", Locale.US);

    private final String pattern;
    private final Locale locale;

    private DateTimeFormatter(String pattern, Locale locale) {
        this.pattern = pattern;
        this.locale = locale == null ? Locale.getDefault() : locale;
    }

    public static DateTimeFormatter ofPattern(String pattern) {
        return ofPattern(pattern, Locale.getDefault());
    }

    public static DateTimeFormatter ofPattern(String pattern, Locale locale) {
        if (pattern == null) throw new NullPointerException("pattern");
        if (locale == null) throw new NullPointerException("locale");
        return new DateTimeFormatter(pattern, locale);
    }

    public Locale getLocale() { return locale; }

    public DateTimeFormatter withLocale(Locale locale) {
        if (locale == null) throw new NullPointerException("locale");
        return new DateTimeFormatter(pattern, locale);
    }

    public String format(TemporalAccessor temporal) {
        if (temporal == null) throw new NullPointerException("temporal");
        if (this == ISO_INSTANT && temporal instanceof Instant) {
            return temporal.toString();
        }
        LocalDate date = null;
        LocalTime time = null;
        ZoneOffset offset = null;
        ZoneId zone = null;
        if (temporal instanceof LocalDate) {
            date = (LocalDate) temporal;
        } else if (temporal instanceof LocalTime) {
            time = (LocalTime) temporal;
        } else if (temporal instanceof LocalDateTime) {
            LocalDateTime dt = (LocalDateTime) temporal;
            date = dt.toLocalDate();
            time = dt.toLocalTime();
        } else if (temporal instanceof ZonedDateTime) {
            ZonedDateTime zdt = (ZonedDateTime) temporal;
            date = zdt.toLocalDate();
            time = zdt.toLocalTime();
            offset = zdt.getOffset();
            zone = zdt.getZone();
        } else if (temporal instanceof Instant) {
            LocalDateTime dt = LocalDateTime.ofInstant((Instant) temporal, ZoneOffset.UTC);
            date = dt.toLocalDate();
            time = dt.toLocalTime();
            offset = ZoneOffset.UTC;
            zone = ZoneOffset.UTC;
        } else {
            return temporal.toString();
        }
        DateFormatSymbols symbols = new DateFormatSymbols(locale);
        StringBuilder out = new StringBuilder();
        int len = pattern.length();
        int i = 0;
        while (i < len) {
            char c = pattern.charAt(i);
            if (c == '\'') {
                i++;
                if (i < len && pattern.charAt(i) == '\'') {
                    out.append('\'');
                    i++;
                } else {
                    while (i < len) {
                        char lit = pattern.charAt(i++);
                        if (lit == '\'') {
                            if (i < len && pattern.charAt(i) == '\'') {
                                out.append('\'');
                                i++;
                            } else {
                                break;
                            }
                        } else {
                            out.append(lit);
                        }
                    }
                }
                continue;
            }
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) {
                int start = i;
                while (i < len && pattern.charAt(i) == c) i++;
                int count = i - start;
                appendField(out, c, count, date, time, offset, zone, symbols);
            } else {
                out.append(c);
                i++;
            }
        }
        return out.toString();
    }

    private static void appendField(StringBuilder out, char field, int count,
            LocalDate date, LocalTime time, ZoneOffset offset, ZoneId zone,
            DateFormatSymbols symbols) {
        switch (field) {
            case 'y':
            case 'u': {
                int y = requireDate(date, field).getYear();
                if (count == 2) appendPadded(out, Math.abs(y) % 100, 2);
                else appendPadded(out, y, count);
                break;
            }
            case 'M':
            case 'L': {
                int m = requireDate(date, field).getMonthValue();
                if (count >= 4) out.append(symbols.getMonths()[m - 1]);
                else if (count == 3) out.append(symbols.getShortMonths()[m - 1]);
                else appendPadded(out, m, count);
                break;
            }
            case 'd': {
                appendPadded(out, requireDate(date, field).getDayOfMonth(), count);
                break;
            }
            case 'D': {
                appendPadded(out, requireDate(date, field).getDayOfYear(), count);
                break;
            }
            case 'E': {
                DayOfWeek dow = requireDate(date, field).getDayOfWeek();
                // DateFormatSymbols weekdays are 1-based starting at Sunday.
                int calDow = (dow.getValue() % 7) + 1;
                if (count >= 4) out.append(symbols.getWeekdays()[calDow]);
                else out.append(symbols.getShortWeekdays()[calDow]);
                break;
            }
            case 'H': {
                appendPadded(out, requireTime(time, field).getHour(), count);
                break;
            }
            case 'k': {
                int h = requireTime(time, field).getHour();
                appendPadded(out, h == 0 ? 24 : h, count);
                break;
            }
            case 'h': {
                int h = requireTime(time, field).getHour() % 12;
                appendPadded(out, h == 0 ? 12 : h, count);
                break;
            }
            case 'K': {
                appendPadded(out, requireTime(time, field).getHour() % 12, count);
                break;
            }
            case 'm': {
                appendPadded(out, requireTime(time, field).getMinute(), count);
                break;
            }
            case 's': {
                appendPadded(out, requireTime(time, field).getSecond(), count);
                break;
            }
            case 'S': {
                int nano = requireTime(time, field).getNano();
                String frac = String.format(Locale.US, "%09d", nano);
                out.append(frac.substring(0, Math.min(count, 9)));
                break;
            }
            case 'a': {
                int h = requireTime(time, field).getHour();
                out.append(symbols.getAmPmStrings()[h < 12 ? 0 : 1]);
                break;
            }
            case 'z':
            case 'V': {
                if (zone != null) out.append(zone.getId());
                else if (offset != null) out.append(offset.getId());
                break;
            }
            case 'Z':
            case 'X':
            case 'x': {
                if (offset != null) out.append(offset.getId());
                break;
            }
            default: {
                for (int j = 0; j < count; j++) out.append(field);
                break;
            }
        }
    }

    private static LocalDate requireDate(LocalDate d, char field) {
        if (d == null) throw new DateTimeException("Unsupported field for temporal: " + field);
        return d;
    }

    private static LocalTime requireTime(LocalTime t, char field) {
        if (t == null) throw new DateTimeException("Unsupported field for temporal: " + field);
        return t;
    }

    private static void appendPadded(StringBuilder out, int value, int minWidth) {
        if (value < 0) {
            out.append('-');
            value = -value;
        }
        String digits = Integer.toString(value);
        for (int i = digits.length(); i < minWidth; i++) out.append('0');
        out.append(digits);
    }

    public LocalDate parseLocalDate(CharSequence text) {
        if (text == null) throw new NullPointerException("text");
        String s = text.toString().trim();
        ParsedFields f = parseWithPattern(s);
        if (f.hasDate) {
            return LocalDate.of(f.year, f.month, f.day);
        }
        // Fallback for ISO yyyy-MM-dd strings.
        String[] parts = s.split("-");
        if (parts.length == 3) {
            try {
                return LocalDate.of(Integer.parseInt(parts[0]), Integer.parseInt(parts[1]),
                        Integer.parseInt(parts[2]));
            } catch (RuntimeException e) {
                throw new DateTimeParseException("Text '" + s + "' could not be parsed", s, 0, e);
            }
        }
        throw new DateTimeParseException("Text '" + s + "' could not be parsed", s, 0);
    }

    public LocalTime parseLocalTime(CharSequence text) {
        if (text == null) throw new NullPointerException("text");
        String s = text.toString().trim();
        ParsedFields f = parseWithPattern(s);
        if (f.hasTime) {
            return LocalTime.of(f.resolvedHour(), f.minute, f.second, f.nano);
        }
        // Fallback for ISO HH:mm[:ss[.SSS]] strings.
        String[] parts = s.split(":");
        if (parts.length >= 2 && parts.length <= 3) {
            try {
                int h = Integer.parseInt(parts[0]);
                int m = Integer.parseInt(parts[1]);
                int sec = 0;
                int nano = 0;
                if (parts.length == 3) {
                    int dot = parts[2].indexOf('.');
                    if (dot >= 0) {
                        sec = Integer.parseInt(parts[2].substring(0, dot));
                        nano = parseFractionNanos(parts[2].substring(dot + 1));
                    } else {
                        sec = Integer.parseInt(parts[2]);
                    }
                }
                return LocalTime.of(h, m, sec, nano);
            } catch (RuntimeException e) {
                throw new DateTimeParseException("Text '" + s + "' could not be parsed", s, 0, e);
            }
        }
        throw new DateTimeParseException("Text '" + s + "' could not be parsed", s, 0);
    }

    public LocalDateTime parseLocalDateTime(CharSequence text) {
        if (text == null) throw new NullPointerException("text");
        String s = text.toString().trim();
        ParsedFields f = parseWithPattern(s);
        if (f.hasDate && f.hasTime) {
            return LocalDateTime.of(f.year, f.month, f.day, f.resolvedHour(), f.minute, f.second, f.nano);
        }
        int tIdx = s.indexOf('T');
        if (tIdx < 0) tIdx = s.indexOf(' ');
        if (tIdx > 0) {
            return LocalDateTime.of(
                    ISO_LOCAL_DATE.parseLocalDate(s.substring(0, tIdx)),
                    ISO_LOCAL_TIME.parseLocalTime(s.substring(tIdx + 1)));
        }
        throw new DateTimeParseException("Text '" + s + "' could not be parsed", s, 0);
    }

    private static int parseFractionNanos(String frac) {
        StringBuilder sb = new StringBuilder(9);
        for (int i = 0; i < frac.length() && sb.length() < 9; i++) {
            char c = frac.charAt(i);
            if (c < '0' || c > '9') break;
            sb.append(c);
        }
        while (sb.length() < 9) sb.append('0');
        return Integer.parseInt(sb.toString());
    }

    private static final class ParsedFields {
        int year = 1970;
        int month = 1;
        int day = 1;
        int hour = 0;
        int minute = 0;
        int second = 0;
        int nano = 0;
        boolean hasDate;
        boolean hasTime;
        boolean is12Hour;
        boolean isPm;

        int resolvedHour() {
            if (!is12Hour) return hour;
            int h = hour % 12;
            return isPm ? h + 12 : h;
        }
    }

    private ParsedFields parseWithPattern(String input) {
        ParsedFields f = new ParsedFields();
        int pi = 0;
        int si = 0;
        int plen = pattern.length();
        int slen = input.length();
        while (pi < plen && si <= slen) {
            char c = pattern.charAt(pi);
            if (c == '\'') {
                pi++;
                while (pi < plen && pattern.charAt(pi) != '\'') {
                    if (si >= slen || input.charAt(si) != pattern.charAt(pi)) return new ParsedFields();
                    pi++;
                    si++;
                }
                if (pi < plen) pi++;
                continue;
            }
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) {
                int start = pi;
                while (pi < plen && pattern.charAt(pi) == c) pi++;
                int count = pi - start;
                if (c == 'a') {
                    if (si + 2 <= slen) {
                        String tok = input.substring(si, si + 2);
                        if ("PM".equalsIgnoreCase(tok)) { f.isPm = true; si += 2; continue; }
                        if ("AM".equalsIgnoreCase(tok)) { f.isPm = false; si += 2; continue; }
                    }
                    return new ParsedFields();
                }
                if (si >= slen || input.charAt(si) < '0' || input.charAt(si) > '9') {
                    return new ParsedFields();
                }
                int maxDigits = (c == 'y' || c == 'u') ? Math.max(count, 4)
                        : (c == 'S' ? 9 : Math.max(count, 2));
                int dStart = si;
                while (si < slen && (si - dStart) < maxDigits
                        && input.charAt(si) >= '0' && input.charAt(si) <= '9') {
                    si++;
                }
                String numStr = input.substring(dStart, si);
                int val = Integer.parseInt(numStr);
                switch (c) {
                    case 'y':
                    case 'u':
                        f.year = (count == 2 && numStr.length() == 2) ? (2000 + val) : val;
                        f.hasDate = true;
                        break;
                    case 'M':
                    case 'L':
                        f.month = val;
                        f.hasDate = true;
                        break;
                    case 'd':
                        f.day = val;
                        f.hasDate = true;
                        break;
                    case 'H':
                    case 'k':
                        f.hour = (c == 'k' && val == 24) ? 0 : val;
                        f.hasTime = true;
                        break;
                    case 'h':
                    case 'K':
                        f.hour = val;
                        f.is12Hour = true;
                        f.hasTime = true;
                        break;
                    case 'm':
                        f.minute = val;
                        f.hasTime = true;
                        break;
                    case 's':
                        f.second = val;
                        f.hasTime = true;
                        break;
                    case 'S':
                        f.nano = parseFractionNanos(numStr);
                        f.hasTime = true;
                        break;
                    default:
                        break;
                }
            } else {
                if (si >= slen || input.charAt(si) != c) return new ParsedFields();
                pi++;
                si++;
            }
        }
        return (pi == plen && si == slen) ? f : new ParsedFields();
    }
}
