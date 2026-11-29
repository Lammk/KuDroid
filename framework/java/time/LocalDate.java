package java.time;

import java.io.Serializable;
import java.time.chrono.ChronoLocalDate;
import java.time.format.DateTimeFormatter;
import java.time.temporal.ChronoUnit;
import java.time.temporal.Temporal;
import java.time.temporal.TemporalAdjuster;
import java.time.temporal.TemporalUnit;

public final class LocalDate implements ChronoLocalDate, Serializable {
    public static final LocalDate MIN = LocalDate.of(-999999999, 1, 1);
    public static final LocalDate MAX = LocalDate.of(999999999, 12, 31);
    public static final LocalDate EPOCH = LocalDate.of(1970, 1, 1);

    private final int year;
    private final short month;
    private final short day;

    private LocalDate(int year, int month, int day) {
        this.year = year;
        this.month = (short) month;
        this.day = (short) day;
    }

    public static boolean isLeapYear(long prolepticYear) {
        return (prolepticYear & 3L) == 0L && ((prolepticYear % 100L) != 0L || (prolepticYear % 400L) == 0L);
    }

    static int daysInMonth(int year, int month) {
        switch (month) {
            case 2: return isLeapYear(year) ? 29 : 28;
            case 4:
            case 6:
            case 9:
            case 11: return 30;
            default: return 31;
        }
    }

    public static LocalDate now() {
        return now(ZoneId.systemDefault());
    }

    public static LocalDate now(ZoneId zone) {
        return LocalDateTime.ofInstant(Instant.now(), zone).toLocalDate();
    }

    public static LocalDate of(int year, Month month, int dayOfMonth) {
        if (month == null) throw new NullPointerException("month");
        return of(year, month.getValue(), dayOfMonth);
    }

    public static LocalDate of(int year, int month, int dayOfMonth) {
        if (year < -999999999 || year > 999999999) {
            throw new DateTimeException("Invalid year: " + year);
        }
        if (month < 1 || month > 12) {
            throw new DateTimeException("Invalid month: " + month);
        }
        int maxDay = daysInMonth(year, month);
        if (dayOfMonth < 1 || dayOfMonth > maxDay) {
            throw new DateTimeException("Invalid day " + dayOfMonth + " for " + year + "-" + month);
        }
        return new LocalDate(year, month, dayOfMonth);
    }

    public static LocalDate ofYearDay(int year, int dayOfYear) {
        int maxDay = isLeapYear(year) ? 366 : 365;
        if (dayOfYear < 1 || dayOfYear > maxDay) {
            throw new DateTimeException("Invalid dayOfYear: " + dayOfYear);
        }
        return ofEpochDay(toEpochDay(year, 1, 1) + dayOfYear - 1L);
    }

    public static LocalDate ofEpochDay(long epochDay) {
        long z = epochDay + 719468L;
        long era = (z >= 0L ? z : z - 146096L) / 146097L;
        long doe = z - era * 146097L;
        long yoe = (doe - doe / 1460L + doe / 36524L - doe / 146096L) / 365L;
        long y = yoe + era * 400L;
        long doy = doe - (365L * yoe + yoe / 4L - yoe / 100L);
        long mp = (5L * doy + 2L) / 153L;
        int d = (int) (doy - (153L * mp + 2L) / 5L + 1L);
        int m = (int) (mp + (mp < 10L ? 3L : -9L));
        int year = (int) (y + (m <= 2 ? 1L : 0L));
        return new LocalDate(year, m, d);
    }

    static long toEpochDay(int year, int month, int day) {
        long y = year - (month <= 2 ? 1 : 0);
        long era = (y >= 0L ? y : y - 399L) / 400L;
        long yoe = y - era * 400L;
        long doy = (153L * (month + (month > 2 ? -3 : 9)) + 2L) / 5L + day - 1L;
        long doe = yoe * 365L + yoe / 4L - yoe / 100L + doy;
        return era * 146097L + doe - 719468L;
    }

    public static LocalDate parse(CharSequence text) {
        return DateTimeFormatter.ISO_LOCAL_DATE.parseLocalDate(text);
    }

    public static LocalDate parse(CharSequence text, DateTimeFormatter formatter) {
        if (formatter == null) throw new NullPointerException("formatter");
        return formatter.parseLocalDate(text);
    }

    public int getYear() { return year; }
    public int getMonthValue() { return month; }
    public Month getMonth() { return Month.of(month); }
    public int getDayOfMonth() { return day; }

    public int getDayOfYear() {
        return (int) (toEpochDay() - toEpochDay(year, 1, 1) + 1L);
    }

    public DayOfWeek getDayOfWeek() {
        int dow0 = (int) Math.floorMod(toEpochDay() + 3L, 7L);
        return DayOfWeek.of(dow0 + 1);
    }

    @Override
    public boolean isLeapYear() {
        return isLeapYear(year);
    }

    @Override
    public int lengthOfMonth() {
        return daysInMonth(year, month);
    }

    @Override
    public int lengthOfYear() {
        return isLeapYear() ? 366 : 365;
    }

    @Override
    public LocalDate with(TemporalAdjuster adjuster) {
        if (adjuster instanceof LocalDate) return (LocalDate) adjuster;
        return (LocalDate) adjuster.adjustInto(this);
    }

    public LocalDate withYear(int year) {
        if (this.year == year) return this;
        return resolvePreviousValid(year, month, day);
    }

    public LocalDate withMonth(int month) {
        if (this.month == month) return this;
        if (month < 1 || month > 12) throw new DateTimeException("Invalid month: " + month);
        return resolvePreviousValid(year, month, day);
    }

    public LocalDate withDayOfMonth(int dayOfMonth) {
        if (this.day == dayOfMonth) return this;
        return of(year, month, dayOfMonth);
    }

    public LocalDate withDayOfYear(int dayOfYear) {
        if (getDayOfYear() == dayOfYear) return this;
        return ofYearDay(year, dayOfYear);
    }

    private static LocalDate resolvePreviousValid(int year, int month, int day) {
        int maxDay = daysInMonth(year, month);
        return of(year, month, Math.min(day, maxDay));
    }

    public LocalDate plusYears(long yearsToAdd) {
        if (yearsToAdd == 0L) return this;
        return resolvePreviousValid((int) (year + yearsToAdd), month, day);
    }

    public LocalDate plusMonths(long monthsToAdd) {
        if (monthsToAdd == 0L) return this;
        long monthCount = year * 12L + (month - 1);
        long calcMonths = monthCount + monthsToAdd;
        int newYear = (int) Math.floorDiv(calcMonths, 12L);
        int newMonth = (int) Math.floorMod(calcMonths, 12L) + 1;
        return resolvePreviousValid(newYear, newMonth, day);
    }

    public LocalDate plusWeeks(long weeksToAdd) {
        return plusDays(Math.multiplyExact(weeksToAdd, 7L));
    }

    public LocalDate plusDays(long daysToAdd) {
        if (daysToAdd == 0L) return this;
        return ofEpochDay(Math.addExact(toEpochDay(), daysToAdd));
    }

    public LocalDate minusYears(long yearsToSubtract) {
        return yearsToSubtract == Long.MIN_VALUE
                ? plusYears(Long.MAX_VALUE).plusYears(1L)
                : plusYears(-yearsToSubtract);
    }

    public LocalDate minusMonths(long monthsToSubtract) {
        return monthsToSubtract == Long.MIN_VALUE
                ? plusMonths(Long.MAX_VALUE).plusMonths(1L)
                : plusMonths(-monthsToSubtract);
    }

    public LocalDate minusWeeks(long weeksToSubtract) {
        return weeksToSubtract == Long.MIN_VALUE
                ? plusWeeks(Long.MAX_VALUE).plusWeeks(1L)
                : plusWeeks(-weeksToSubtract);
    }

    public LocalDate minusDays(long daysToSubtract) {
        return daysToSubtract == Long.MIN_VALUE
                ? plusDays(Long.MAX_VALUE).plusDays(1L)
                : plusDays(-daysToSubtract);
    }

    @Override
    public LocalDate plus(long amountToAdd, TemporalUnit unit) {
        if (unit instanceof ChronoUnit) {
            switch ((ChronoUnit) unit) {
                case DAYS: return plusDays(amountToAdd);
                case WEEKS: return plusWeeks(amountToAdd);
                case MONTHS: return plusMonths(amountToAdd);
                case YEARS: return plusYears(amountToAdd);
                case DECADES: return plusYears(Math.multiplyExact(amountToAdd, 10L));
                case CENTURIES: return plusYears(Math.multiplyExact(amountToAdd, 100L));
                case MILLENNIA: return plusYears(Math.multiplyExact(amountToAdd, 1000L));
                default: throw new DateTimeException("Unsupported unit: " + unit);
            }
        }
        return unit.addTo(this, amountToAdd);
    }

    @Override
    public LocalDate minus(long amountToSubtract, TemporalUnit unit) {
        return amountToSubtract == Long.MIN_VALUE
                ? plus(Long.MAX_VALUE, unit).plus(1L, unit)
                : plus(-amountToSubtract, unit);
    }

    private long getProlepticMonth() {
        return year * 12L + month - 1L;
    }

    long monthsUntil(LocalDate end) {
        long packed1 = getProlepticMonth() * 32L + day;
        long packed2 = end.getProlepticMonth() * 32L + end.day;
        return (packed2 - packed1) / 32L;
    }

    @Override
    public long until(Temporal endExclusive, TemporalUnit unit) {
        LocalDate end;
        if (endExclusive instanceof LocalDate) end = (LocalDate) endExclusive;
        else if (endExclusive instanceof LocalDateTime) end = ((LocalDateTime) endExclusive).toLocalDate();
        else if (endExclusive instanceof ZonedDateTime) end = ((ZonedDateTime) endExclusive).toLocalDate();
        else throw new DateTimeException("Cannot convert to LocalDate: " + endExclusive);
        if (unit instanceof ChronoUnit) {
            switch ((ChronoUnit) unit) {
                case DAYS: return end.toEpochDay() - toEpochDay();
                case WEEKS: return (end.toEpochDay() - toEpochDay()) / 7L;
                case MONTHS: return monthsUntil(end);
                case YEARS: return monthsUntil(end) / 12L;
                case DECADES: return monthsUntil(end) / 120L;
                case CENTURIES: return monthsUntil(end) / 1200L;
                case MILLENNIA: return monthsUntil(end) / 12000L;
                default: throw new DateTimeException("Unsupported unit: " + unit);
            }
        }
        return unit.between(this, end);
    }

    public LocalDateTime atStartOfDay() {
        return LocalDateTime.of(this, LocalTime.MIDNIGHT);
    }

    public ZonedDateTime atStartOfDay(ZoneId zone) {
        return ZonedDateTime.of(this, LocalTime.MIDNIGHT, zone);
    }

    public LocalDateTime atTime(LocalTime time) {
        return LocalDateTime.of(this, time);
    }

    public LocalDateTime atTime(int hour, int minute) {
        return atTime(LocalTime.of(hour, minute));
    }

    public LocalDateTime atTime(int hour, int minute, int second) {
        return atTime(LocalTime.of(hour, minute, second));
    }

    public String format(DateTimeFormatter formatter) {
        if (formatter == null) throw new NullPointerException("formatter");
        return formatter.format(this);
    }

    @Override
    public long toEpochDay() {
        return toEpochDay(year, month, day);
    }

    @Override
    public Temporal adjustInto(Temporal temporal) {
        if (temporal instanceof LocalDate) return this;
        if (temporal instanceof LocalDateTime) return LocalDateTime.of(this, ((LocalDateTime) temporal).toLocalTime());
        if (temporal instanceof ZonedDateTime) {
            ZonedDateTime zdt = (ZonedDateTime) temporal;
            return ZonedDateTime.of(this, zdt.toLocalTime(), zdt.getZone());
        }
        throw new DateTimeException("Unsupported temporal: " + temporal);
    }

    @Override
    public int compareTo(ChronoLocalDate other) {
        if (other instanceof LocalDate) {
            LocalDate o = (LocalDate) other;
            int cmp = year - o.year;
            if (cmp == 0) {
                cmp = month - o.month;
                if (cmp == 0) cmp = day - o.day;
            }
            return cmp;
        }
        return Long.compare(toEpochDay(), other.toEpochDay());
    }

    @Override
    public boolean isAfter(ChronoLocalDate other) {
        return compareTo(other) > 0;
    }

    @Override
    public boolean isBefore(ChronoLocalDate other) {
        return compareTo(other) < 0;
    }

    @Override
    public boolean isEqual(ChronoLocalDate other) {
        return compareTo(other) == 0;
    }

    @Override
    public boolean equals(Object obj) {
        if (this == obj) return true;
        if (obj instanceof LocalDate) {
            LocalDate o = (LocalDate) obj;
            return year == o.year && month == o.month && day == o.day;
        }
        return false;
    }

    @Override
    public int hashCode() {
        return (year & 0xFFFFF800) ^ ((year << 11) + (month << 6) + day);
    }

    @Override
    public String toString() {
        StringBuilder sb = new StringBuilder(10);
        int absYear = Math.abs(year);
        if (absYear < 1000) {
            if (year < 0) sb.append('-');
            if (absYear < 100) sb.append('0');
            if (absYear < 10) sb.append('0');
            sb.append('0').append(absYear);
        } else {
            if (year > 9999) sb.append('+');
            sb.append(year);
        }
        sb.append(month < 10 ? "-0" : "-").append(month);
        sb.append(day < 10 ? "-0" : "-").append(day);
        return sb.toString();
    }
}
