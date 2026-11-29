package java.time;

import java.io.Serializable;
import java.time.format.DateTimeFormatter;
import java.time.temporal.ChronoUnit;
import java.time.temporal.Temporal;
import java.time.temporal.TemporalAdjuster;
import java.time.temporal.TemporalUnit;

public final class LocalTime implements Temporal, TemporalAdjuster, Comparable<LocalTime>, Serializable {
    public static final LocalTime MIN = new LocalTime(0, 0, 0, 0);
    public static final LocalTime MAX = new LocalTime(23, 59, 59, 999999999);
    public static final LocalTime MIDNIGHT = MIN;
    public static final LocalTime NOON = new LocalTime(12, 0, 0, 0);

    static final long NANOS_PER_SECOND = 1000000000L;
    static final long NANOS_PER_MINUTE = NANOS_PER_SECOND * 60L;
    static final long NANOS_PER_HOUR = NANOS_PER_MINUTE * 60L;
    static final long NANOS_PER_DAY = NANOS_PER_HOUR * 24L;

    private final byte hour;
    private final byte minute;
    private final byte second;
    private final int nano;

    private LocalTime(int hour, int minute, int second, int nanoOfSecond) {
        this.hour = (byte) hour;
        this.minute = (byte) minute;
        this.second = (byte) second;
        this.nano = nanoOfSecond;
    }

    public static LocalTime now() {
        return now(ZoneId.systemDefault());
    }

    public static LocalTime now(ZoneId zone) {
        return LocalDateTime.ofInstant(Instant.now(), zone).toLocalTime();
    }

    public static LocalTime of(int hour, int minute) {
        return of(hour, minute, 0, 0);
    }

    public static LocalTime of(int hour, int minute, int second) {
        return of(hour, minute, second, 0);
    }

    public static LocalTime of(int hour, int minute, int second, int nanoOfSecond) {
        if (hour < 0 || hour > 23) throw new DateTimeException("Invalid hour: " + hour);
        if (minute < 0 || minute > 59) throw new DateTimeException("Invalid minute: " + minute);
        if (second < 0 || second > 59) throw new DateTimeException("Invalid second: " + second);
        if (nanoOfSecond < 0 || nanoOfSecond > 999999999) {
            throw new DateTimeException("Invalid nano: " + nanoOfSecond);
        }
        return new LocalTime(hour, minute, second, nanoOfSecond);
    }

    public static LocalTime ofSecondOfDay(long secondOfDay) {
        if (secondOfDay < 0 || secondOfDay >= 86400) {
            throw new DateTimeException("Invalid secondOfDay: " + secondOfDay);
        }
        int hours = (int) (secondOfDay / 3600L);
        secondOfDay -= hours * 3600L;
        int minutes = (int) (secondOfDay / 60L);
        int secs = (int) (secondOfDay - minutes * 60L);
        return new LocalTime(hours, minutes, secs, 0);
    }

    public static LocalTime ofNanoOfDay(long nanoOfDay) {
        if (nanoOfDay < 0 || nanoOfDay >= NANOS_PER_DAY) {
            throw new DateTimeException("Invalid nanoOfDay: " + nanoOfDay);
        }
        int hours = (int) (nanoOfDay / NANOS_PER_HOUR);
        nanoOfDay -= hours * NANOS_PER_HOUR;
        int minutes = (int) (nanoOfDay / NANOS_PER_MINUTE);
        nanoOfDay -= minutes * NANOS_PER_MINUTE;
        int secs = (int) (nanoOfDay / NANOS_PER_SECOND);
        int nanos = (int) (nanoOfDay - secs * NANOS_PER_SECOND);
        return new LocalTime(hours, minutes, secs, nanos);
    }

    public static LocalTime parse(CharSequence text) {
        return DateTimeFormatter.ISO_LOCAL_TIME.parseLocalTime(text);
    }

    public static LocalTime parse(CharSequence text, DateTimeFormatter formatter) {
        if (formatter == null) throw new NullPointerException("formatter");
        return formatter.parseLocalTime(text);
    }

    public int getHour() { return hour; }
    public int getMinute() { return minute; }
    public int getSecond() { return second; }
    public int getNano() { return nano; }

    public int toSecondOfDay() {
        return hour * 3600 + minute * 60 + second;
    }

    public long toNanoOfDay() {
        return hour * NANOS_PER_HOUR + minute * NANOS_PER_MINUTE
                + second * NANOS_PER_SECOND + nano;
    }

    public LocalTime withHour(int hour) {
        if (this.hour == hour) return this;
        return of(hour, minute, second, nano);
    }

    public LocalTime withMinute(int minute) {
        if (this.minute == minute) return this;
        return of(hour, minute, second, nano);
    }

    public LocalTime withSecond(int second) {
        if (this.second == second) return this;
        return of(hour, minute, second, nano);
    }

    public LocalTime withNano(int nanoOfSecond) {
        if (this.nano == nanoOfSecond) return this;
        return of(hour, minute, second, nanoOfSecond);
    }

    public LocalTime plusHours(long hoursToAdd) {
        if (hoursToAdd == 0L) return this;
        int newHour = ((int) (hoursToAdd % 24L) + hour + 24) % 24;
        return new LocalTime(newHour, minute, second, nano);
    }

    public LocalTime plusMinutes(long minutesToAdd) {
        if (minutesToAdd == 0L) return this;
        int mofd = hour * 60 + minute;
        int newMofd = ((int) (minutesToAdd % 1440L) + mofd + 1440) % 1440;
        return new LocalTime(newMofd / 60, newMofd % 60, second, nano);
    }

    public LocalTime plusSeconds(long secondstoAdd) {
        if (secondstoAdd == 0L) return this;
        int sofd = toSecondOfDay();
        int newSofd = ((int) (secondstoAdd % 86400L) + sofd + 86400) % 86400;
        return new LocalTime(newSofd / 3600, (newSofd / 60) % 60, newSofd % 60, nano);
    }

    public LocalTime plusNanos(long nanosToAdd) {
        if (nanosToAdd == 0L) return this;
        long nofd = toNanoOfDay();
        long newNofd = ((nanosToAdd % NANOS_PER_DAY) + nofd + NANOS_PER_DAY) % NANOS_PER_DAY;
        return ofNanoOfDay(newNofd);
    }

    public LocalTime minusHours(long hoursToSubtract) {
        return plusHours(-(hoursToSubtract % 24L));
    }

    public LocalTime minusMinutes(long minutesToSubtract) {
        return plusMinutes(-(minutesToSubtract % 1440L));
    }

    public LocalTime minusSeconds(long secondsToSubtract) {
        return plusSeconds(-(secondsToSubtract % 86400L));
    }

    public LocalTime minusNanos(long nanosToSubtract) {
        return plusNanos(-(nanosToSubtract % NANOS_PER_DAY));
    }

    @Override
    public LocalTime plus(long amountToAdd, TemporalUnit unit) {
        if (unit instanceof ChronoUnit) {
            switch ((ChronoUnit) unit) {
                case NANOS: return plusNanos(amountToAdd);
                case MICROS: return plusNanos((amountToAdd % 86400000000L) * 1000L);
                case MILLIS: return plusNanos((amountToAdd % 86400000L) * 1000000L);
                case SECONDS: return plusSeconds(amountToAdd);
                case MINUTES: return plusMinutes(amountToAdd);
                case HOURS: return plusHours(amountToAdd);
                case HALF_DAYS: return plusHours((amountToAdd % 2L) * 12L);
                default: throw new DateTimeException("Unsupported unit: " + unit);
            }
        }
        return unit.addTo(this, amountToAdd);
    }

    @Override
    public LocalTime minus(long amountToSubtract, TemporalUnit unit) {
        return amountToSubtract == Long.MIN_VALUE
                ? plus(Long.MAX_VALUE, unit).plus(1L, unit)
                : plus(-amountToSubtract, unit);
    }

    @Override
    public long until(Temporal endExclusive, TemporalUnit unit) {
        LocalTime end;
        if (endExclusive instanceof LocalTime) end = (LocalTime) endExclusive;
        else if (endExclusive instanceof LocalDateTime) end = ((LocalDateTime) endExclusive).toLocalTime();
        else if (endExclusive instanceof ZonedDateTime) end = ((ZonedDateTime) endExclusive).toLocalTime();
        else throw new DateTimeException("Cannot convert to LocalTime: " + endExclusive);
        if (unit instanceof ChronoUnit) {
            long nanosUntil = end.toNanoOfDay() - toNanoOfDay();
            switch ((ChronoUnit) unit) {
                case NANOS: return nanosUntil;
                case MICROS: return nanosUntil / 1000L;
                case MILLIS: return nanosUntil / 1000000L;
                case SECONDS: return nanosUntil / NANOS_PER_SECOND;
                case MINUTES: return nanosUntil / NANOS_PER_MINUTE;
                case HOURS: return nanosUntil / NANOS_PER_HOUR;
                case HALF_DAYS: return nanosUntil / (12L * NANOS_PER_HOUR);
                default: throw new DateTimeException("Unsupported unit: " + unit);
            }
        }
        return unit.between(this, end);
    }

    public String format(DateTimeFormatter formatter) {
        if (formatter == null) throw new NullPointerException("formatter");
        return formatter.format(this);
    }

    @Override
    public Temporal adjustInto(Temporal temporal) {
        if (temporal instanceof LocalTime) return this;
        if (temporal instanceof LocalDateTime) return LocalDateTime.of(((LocalDateTime) temporal).toLocalDate(), this);
        if (temporal instanceof ZonedDateTime) {
            ZonedDateTime zdt = (ZonedDateTime) temporal;
            return ZonedDateTime.of(zdt.toLocalDate(), this, zdt.getZone());
        }
        throw new DateTimeException("Unsupported temporal: " + temporal);
    }

    public boolean isAfter(LocalTime other) {
        return compareTo(other) > 0;
    }

    public boolean isBefore(LocalTime other) {
        return compareTo(other) < 0;
    }

    @Override
    public int compareTo(LocalTime other) {
        int cmp = Integer.compare(hour, other.hour);
        if (cmp == 0) {
            cmp = Integer.compare(minute, other.minute);
            if (cmp == 0) {
                cmp = Integer.compare(second, other.second);
                if (cmp == 0) cmp = Integer.compare(nano, other.nano);
            }
        }
        return cmp;
    }

    @Override
    public boolean equals(Object obj) {
        if (this == obj) return true;
        if (obj instanceof LocalTime) {
            LocalTime o = (LocalTime) obj;
            return hour == o.hour && minute == o.minute && second == o.second && nano == o.nano;
        }
        return false;
    }

    @Override
    public int hashCode() {
        long nod = toNanoOfDay();
        return (int) (nod ^ (nod >>> 32));
    }

    @Override
    public String toString() {
        StringBuilder sb = new StringBuilder(18);
        sb.append(hour < 10 ? "0" : "").append(hour);
        sb.append(minute < 10 ? ":0" : ":").append(minute);
        if (second > 0 || nano > 0) {
            sb.append(second < 10 ? ":0" : ":").append(second);
            if (nano > 0) {
                sb.append('.');
                String frac = String.format(java.util.Locale.US, "%09d", nano);
                while (frac.endsWith("000")) frac = frac.substring(0, frac.length() - 3);
                sb.append(frac);
            }
        }
        return sb.toString();
    }
}
