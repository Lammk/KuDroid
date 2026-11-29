package java.time;

import java.io.Serializable;
import java.time.chrono.ChronoLocalDateTime;
import java.time.format.DateTimeFormatter;
import java.time.temporal.ChronoUnit;
import java.time.temporal.Temporal;
import java.time.temporal.TemporalAdjuster;
import java.time.temporal.TemporalUnit;

public final class LocalDateTime implements ChronoLocalDateTime<LocalDate>, Serializable {
    public static final LocalDateTime MIN = LocalDateTime.of(LocalDate.MIN, LocalTime.MIN);
    public static final LocalDateTime MAX = LocalDateTime.of(LocalDate.MAX, LocalTime.MAX);

    private final LocalDate date;
    private final LocalTime time;

    private LocalDateTime(LocalDate date, LocalTime time) {
        this.date = date;
        this.time = time;
    }

    public static LocalDateTime now() {
        return now(ZoneId.systemDefault());
    }

    public static LocalDateTime now(ZoneId zone) {
        return ofInstant(Instant.now(), zone);
    }

    public static LocalDateTime of(int year, Month month, int dayOfMonth, int hour, int minute) {
        return new LocalDateTime(LocalDate.of(year, month, dayOfMonth), LocalTime.of(hour, minute));
    }

    public static LocalDateTime of(int year, Month month, int dayOfMonth, int hour, int minute, int second) {
        return new LocalDateTime(LocalDate.of(year, month, dayOfMonth), LocalTime.of(hour, minute, second));
    }

    public static LocalDateTime of(int year, Month month, int dayOfMonth,
            int hour, int minute, int second, int nanoOfSecond) {
        return new LocalDateTime(LocalDate.of(year, month, dayOfMonth),
                LocalTime.of(hour, minute, second, nanoOfSecond));
    }

    public static LocalDateTime of(int year, int month, int dayOfMonth, int hour, int minute) {
        return new LocalDateTime(LocalDate.of(year, month, dayOfMonth), LocalTime.of(hour, minute));
    }

    public static LocalDateTime of(int year, int month, int dayOfMonth, int hour, int minute, int second) {
        return new LocalDateTime(LocalDate.of(year, month, dayOfMonth), LocalTime.of(hour, minute, second));
    }

    public static LocalDateTime of(int year, int month, int dayOfMonth,
            int hour, int minute, int second, int nanoOfSecond) {
        return new LocalDateTime(LocalDate.of(year, month, dayOfMonth),
                LocalTime.of(hour, minute, second, nanoOfSecond));
    }

    public static LocalDateTime of(LocalDate date, LocalTime time) {
        if (date == null) throw new NullPointerException("date");
        if (time == null) throw new NullPointerException("time");
        return new LocalDateTime(date, time);
    }

    public static LocalDateTime ofInstant(Instant instant, ZoneId zone) {
        if (instant == null) throw new NullPointerException("instant");
        if (zone == null) throw new NullPointerException("zone");
        ZoneOffset offset = zone.offsetForEpochSecond(instant.getEpochSecond());
        return ofEpochSecond(instant.getEpochSecond(), instant.getNano(), offset);
    }

    public static LocalDateTime ofEpochSecond(long epochSecond, int nanoOfSecond, ZoneOffset offset) {
        if (offset == null) throw new NullPointerException("offset");
        long localSecond = epochSecond + offset.getTotalSeconds();
        long localEpochDay = Math.floorDiv(localSecond, 86400L);
        int secsOfDay = (int) Math.floorMod(localSecond, 86400L);
        LocalDate d = LocalDate.ofEpochDay(localEpochDay);
        LocalTime t = LocalTime.ofNanoOfDay(secsOfDay * LocalTime.NANOS_PER_SECOND + nanoOfSecond);
        return new LocalDateTime(d, t);
    }

    public static LocalDateTime parse(CharSequence text) {
        return DateTimeFormatter.ISO_LOCAL_DATE_TIME.parseLocalDateTime(text);
    }

    public static LocalDateTime parse(CharSequence text, DateTimeFormatter formatter) {
        if (formatter == null) throw new NullPointerException("formatter");
        return formatter.parseLocalDateTime(text);
    }

    @Override public LocalDate toLocalDate() { return date; }
    @Override public LocalTime toLocalTime() { return time; }

    public int getYear() { return date.getYear(); }
    public int getMonthValue() { return date.getMonthValue(); }
    public Month getMonth() { return date.getMonth(); }
    public int getDayOfMonth() { return date.getDayOfMonth(); }
    public int getDayOfYear() { return date.getDayOfYear(); }
    public DayOfWeek getDayOfWeek() { return date.getDayOfWeek(); }
    public int getHour() { return time.getHour(); }
    public int getMinute() { return time.getMinute(); }
    public int getSecond() { return time.getSecond(); }
    public int getNano() { return time.getNano(); }

    private LocalDateTime with(LocalDate newDate, LocalTime newTime) {
        if (date == newDate && time == newTime) return this;
        return new LocalDateTime(newDate, newTime);
    }

    @Override
    public LocalDateTime with(TemporalAdjuster adjuster) {
        if (adjuster instanceof LocalDate) return with((LocalDate) adjuster, time);
        if (adjuster instanceof LocalTime) return with(date, (LocalTime) adjuster);
        if (adjuster instanceof LocalDateTime) return (LocalDateTime) adjuster;
        return (LocalDateTime) adjuster.adjustInto(this);
    }

    public LocalDateTime withYear(int year) { return with(date.withYear(year), time); }
    public LocalDateTime withMonth(int month) { return with(date.withMonth(month), time); }
    public LocalDateTime withDayOfMonth(int dayOfMonth) { return with(date.withDayOfMonth(dayOfMonth), time); }
    public LocalDateTime withDayOfYear(int dayOfYear) { return with(date.withDayOfYear(dayOfYear), time); }
    public LocalDateTime withHour(int hour) { return with(date, time.withHour(hour)); }
    public LocalDateTime withMinute(int minute) { return with(date, time.withMinute(minute)); }
    public LocalDateTime withSecond(int second) { return with(date, time.withSecond(second)); }
    public LocalDateTime withNano(int nanoOfSecond) { return with(date, time.withNano(nanoOfSecond)); }

    public LocalDateTime plusYears(long years) { return with(date.plusYears(years), time); }
    public LocalDateTime plusMonths(long months) { return with(date.plusMonths(months), time); }
    public LocalDateTime plusWeeks(long weeks) { return with(date.plusWeeks(weeks), time); }
    public LocalDateTime plusDays(long days) { return with(date.plusDays(days), time); }

    public LocalDateTime plusHours(long hours) { return plusWithOverflow(date, hours, 0L, 0L, 0L, 1); }
    public LocalDateTime plusMinutes(long minutes) { return plusWithOverflow(date, 0L, minutes, 0L, 0L, 1); }
    public LocalDateTime plusSeconds(long seconds) { return plusWithOverflow(date, 0L, 0L, seconds, 0L, 1); }
    public LocalDateTime plusNanos(long nanos) { return plusWithOverflow(date, 0L, 0L, 0L, nanos, 1); }

    public LocalDateTime minusYears(long years) { return with(date.minusYears(years), time); }
    public LocalDateTime minusMonths(long months) { return with(date.minusMonths(months), time); }
    public LocalDateTime minusWeeks(long weeks) { return with(date.minusWeeks(weeks), time); }
    public LocalDateTime minusDays(long days) { return with(date.minusDays(days), time); }

    public LocalDateTime minusHours(long hours) { return plusWithOverflow(date, hours, 0L, 0L, 0L, -1); }
    public LocalDateTime minusMinutes(long minutes) { return plusWithOverflow(date, 0L, minutes, 0L, 0L, -1); }
    public LocalDateTime minusSeconds(long seconds) { return plusWithOverflow(date, 0L, 0L, seconds, 0L, -1); }
    public LocalDateTime minusNanos(long nanos) { return plusWithOverflow(date, 0L, 0L, 0L, nanos, -1); }

    private LocalDateTime plusWithOverflow(LocalDate newDate, long hours, long minutes,
            long seconds, long nanos, int sign) {
        if ((hours | minutes | seconds | nanos) == 0L) return with(newDate, time);
        long totDays = nanos / LocalTime.NANOS_PER_DAY
                + seconds / 86400L
                + minutes / 1440L
                + hours / 24L;
        totDays *= sign;
        long totNanos = (nanos % LocalTime.NANOS_PER_DAY)
                + (seconds % 86400L) * LocalTime.NANOS_PER_SECOND
                + (minutes % 1440L) * LocalTime.NANOS_PER_MINUTE
                + (hours % 24L) * LocalTime.NANOS_PER_HOUR;
        long curNoD = time.toNanoOfDay();
        totNanos = totNanos * sign + curNoD;
        totDays += Math.floorDiv(totNanos, LocalTime.NANOS_PER_DAY);
        long newNoD = Math.floorMod(totNanos, LocalTime.NANOS_PER_DAY);
        LocalTime newTime = (newNoD == curNoD ? time : LocalTime.ofNanoOfDay(newNoD));
        return with(newDate.plusDays(totDays), newTime);
    }

    @Override
    public LocalDateTime plus(long amountToAdd, TemporalUnit unit) {
        if (unit instanceof ChronoUnit) {
            switch ((ChronoUnit) unit) {
                case NANOS: return plusNanos(amountToAdd);
                case MICROS: return plusDays(amountToAdd / 86400000000L)
                        .plusNanos((amountToAdd % 86400000000L) * 1000L);
                case MILLIS: return plusDays(amountToAdd / 86400000L)
                        .plusNanos((amountToAdd % 86400000L) * 1000000L);
                case SECONDS: return plusSeconds(amountToAdd);
                case MINUTES: return plusMinutes(amountToAdd);
                case HOURS: return plusHours(amountToAdd);
                case HALF_DAYS: return plusDays(amountToAdd / 2L).plusHours((amountToAdd % 2L) * 12L);
                default: return with(date.plus(amountToAdd, unit), time);
            }
        }
        return unit.addTo(this, amountToAdd);
    }

    @Override
    public LocalDateTime minus(long amountToSubtract, TemporalUnit unit) {
        return amountToSubtract == Long.MIN_VALUE
                ? plus(Long.MAX_VALUE, unit).plus(1L, unit)
                : plus(-amountToSubtract, unit);
    }

    @Override
    public long until(Temporal endExclusive, TemporalUnit unit) {
        LocalDateTime end;
        if (endExclusive instanceof LocalDateTime) end = (LocalDateTime) endExclusive;
        else if (endExclusive instanceof ZonedDateTime) end = ((ZonedDateTime) endExclusive).toLocalDateTime();
        else throw new DateTimeException("Cannot convert to LocalDateTime: " + endExclusive);
        if (unit instanceof ChronoUnit) {
            ChronoUnit f = (ChronoUnit) unit;
            if (f.isTimeBased()) {
                long amount = end.date.toEpochDay() - date.toEpochDay();
                long timePart = end.time.toNanoOfDay() - time.toNanoOfDay();
                if (amount > 0 && timePart < 0) {
                    amount--;
                    timePart += LocalTime.NANOS_PER_DAY;
                } else if (amount < 0 && timePart > 0) {
                    amount++;
                    timePart -= LocalTime.NANOS_PER_DAY;
                }
                switch (f) {
                    case NANOS: return Math.addExact(Math.multiplyExact(amount, LocalTime.NANOS_PER_DAY), timePart);
                    case MICROS: return Math.addExact(Math.multiplyExact(amount, 86400000000L), timePart / 1000L);
                    case MILLIS: return Math.addExact(Math.multiplyExact(amount, 86400000L), timePart / 1000000L);
                    case SECONDS: return Math.addExact(Math.multiplyExact(amount, 86400L), timePart / LocalTime.NANOS_PER_SECOND);
                    case MINUTES: return Math.addExact(Math.multiplyExact(amount, 1440L), timePart / LocalTime.NANOS_PER_MINUTE);
                    case HOURS: return Math.addExact(Math.multiplyExact(amount, 24L), timePart / LocalTime.NANOS_PER_HOUR);
                    case HALF_DAYS: return Math.addExact(Math.multiplyExact(amount, 2L), timePart / (12L * LocalTime.NANOS_PER_HOUR));
                    default: throw new DateTimeException("Unsupported unit: " + unit);
                }
            }
            LocalDate endDate = end.date;
            if (endDate.isAfter(date) && end.time.isBefore(time)) {
                endDate = endDate.minusDays(1L);
            } else if (endDate.isBefore(date) && end.time.isAfter(time)) {
                endDate = endDate.plusDays(1L);
            }
            return date.until(endDate, unit);
        }
        return unit.between(this, end);
    }

    @Override
    public ZonedDateTime atZone(ZoneId zone) {
        return ZonedDateTime.of(this, zone);
    }

    public String format(DateTimeFormatter formatter) {
        if (formatter == null) throw new NullPointerException("formatter");
        return formatter.format(this);
    }

    @Override
    public Temporal adjustInto(Temporal temporal) {
        if (temporal instanceof LocalDateTime) return this;
        if (temporal instanceof ZonedDateTime) {
            return ZonedDateTime.of(this, ((ZonedDateTime) temporal).getZone());
        }
        throw new DateTimeException("Unsupported temporal: " + temporal);
    }

    @Override
    public int compareTo(ChronoLocalDateTime<?> other) {
        if (other instanceof LocalDateTime) {
            LocalDateTime o = (LocalDateTime) other;
            int cmp = date.compareTo(o.date);
            if (cmp == 0) cmp = time.compareTo(o.time);
            return cmp;
        }
        return ChronoLocalDateTime.super.compareTo(other);
    }

    @Override
    public boolean isAfter(ChronoLocalDateTime<?> other) {
        return compareTo(other) > 0;
    }

    @Override
    public boolean isBefore(ChronoLocalDateTime<?> other) {
        return compareTo(other) < 0;
    }

    @Override
    public boolean isEqual(ChronoLocalDateTime<?> other) {
        return compareTo(other) == 0;
    }

    @Override
    public boolean equals(Object obj) {
        if (this == obj) return true;
        if (obj instanceof LocalDateTime) {
            LocalDateTime o = (LocalDateTime) obj;
            return date.equals(o.date) && time.equals(o.time);
        }
        return false;
    }

    @Override
    public int hashCode() {
        return date.hashCode() ^ time.hashCode();
    }

    @Override
    public String toString() {
        return date.toString() + "T" + time.toString();
    }
}
