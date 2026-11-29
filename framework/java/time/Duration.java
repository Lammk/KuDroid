package java.time;

import java.io.Serializable;
import java.time.temporal.ChronoUnit;
import java.time.temporal.Temporal;

public final class Duration implements Comparable<Duration>, Serializable {
    public static final Duration ZERO = new Duration(0L, 0);

    private static final long NANOS_PER_SECOND = 1000000000L;
    private static final long NANOS_PER_MILLI = 1000000L;

    private final long seconds;
    private final int nanos;

    private Duration(long seconds, int nanos) {
        this.seconds = seconds;
        this.nanos = nanos;
    }

    private static Duration create(long seconds, int nanoAdjustment) {
        if ((seconds | nanoAdjustment) == 0) return ZERO;
        return new Duration(seconds, nanoAdjustment);
    }

    public static Duration ofDays(long days) {
        return create(Math.multiplyExact(days, 86400L), 0);
    }

    public static Duration ofHours(long hours) {
        return create(Math.multiplyExact(hours, 3600L), 0);
    }

    public static Duration ofMinutes(long minutes) {
        return create(Math.multiplyExact(minutes, 60L), 0);
    }

    public static Duration ofSeconds(long seconds) {
        return create(seconds, 0);
    }

    public static Duration ofSeconds(long seconds, long nanoAdjustment) {
        long secs = Math.addExact(seconds, Math.floorDiv(nanoAdjustment, NANOS_PER_SECOND));
        int nos = (int) Math.floorMod(nanoAdjustment, NANOS_PER_SECOND);
        return create(secs, nos);
    }

    public static Duration ofMillis(long millis) {
        long secs = millis / 1000L;
        int mos = (int) (millis % 1000L);
        if (mos < 0) {
            mos += 1000;
            secs--;
        }
        return create(secs, mos * 1000000);
    }

    public static Duration ofNanos(long nanos) {
        long secs = nanos / NANOS_PER_SECOND;
        int nos = (int) (nanos % NANOS_PER_SECOND);
        if (nos < 0) {
            nos += (int) NANOS_PER_SECOND;
            secs--;
        }
        return create(secs, nos);
    }

    public static Duration between(Temporal startInclusive, Temporal endExclusive) {
        if (startInclusive == null || endExclusive == null) throw new NullPointerException();
        if (startInclusive instanceof Instant && endExclusive instanceof Instant) {
            Instant s = (Instant) startInclusive;
            Instant e = (Instant) endExclusive;
            return ofSeconds(Math.subtractExact(e.getEpochSecond(), s.getEpochSecond()),
                    (long) e.getNano() - s.getNano());
        }
        if (startInclusive instanceof LocalTime && endExclusive instanceof LocalTime) {
            return ofNanos(((LocalTime) endExclusive).toNanoOfDay()
                    - ((LocalTime) startInclusive).toNanoOfDay());
        }
        if (startInclusive instanceof LocalDateTime && endExclusive instanceof LocalDateTime) {
            LocalDateTime s = (LocalDateTime) startInclusive;
            LocalDateTime e = (LocalDateTime) endExclusive;
            long secs = e.toEpochSecond(ZoneOffset.UTC) - s.toEpochSecond(ZoneOffset.UTC);
            long nanoDiff = (long) e.getNano() - s.getNano();
            return ofSeconds(secs, nanoDiff);
        }
        if (startInclusive instanceof ZonedDateTime && endExclusive instanceof ZonedDateTime) {
            return between(((ZonedDateTime) startInclusive).toInstant(),
                    ((ZonedDateTime) endExclusive).toInstant());
        }
        long secs = startInclusive.until(endExclusive, ChronoUnit.SECONDS);
        return ofSeconds(secs);
    }

    public boolean isZero() { return (seconds | nanos) == 0; }
    public boolean isNegative() { return seconds < 0; }
    public long getSeconds() { return seconds; }
    public int getNano() { return nanos; }

    public long toDays() { return seconds / 86400L; }
    public long toHours() { return seconds / 3600L; }
    public long toMinutes() { return seconds / 60L; }
    public long toSeconds() { return seconds; }

    public long toMillis() {
        long tempSeconds = seconds;
        long tempNanos = nanos;
        if (tempSeconds < 0) {
            tempSeconds = tempSeconds + 1;
            tempNanos = tempNanos - NANOS_PER_SECOND;
        }
        long millis = Math.multiplyExact(tempSeconds, 1000L);
        return Math.addExact(millis, tempNanos / NANOS_PER_MILLI);
    }

    public long toNanos() {
        long tempSeconds = seconds;
        long tempNanos = nanos;
        if (tempSeconds < 0) {
            tempSeconds = tempSeconds + 1;
            tempNanos = tempNanos - NANOS_PER_SECOND;
        }
        long total = Math.multiplyExact(tempSeconds, NANOS_PER_SECOND);
        return Math.addExact(total, tempNanos);
    }

    public Duration plus(Duration duration) {
        return plus(duration.seconds, duration.nanos);
    }

    public Duration plusDays(long daysToAdd) {
        return plus(Math.multiplyExact(daysToAdd, 86400L), 0L);
    }

    public Duration plusHours(long hoursToAdd) {
        return plus(Math.multiplyExact(hoursToAdd, 3600L), 0L);
    }

    public Duration plusMinutes(long minutesToAdd) {
        return plus(Math.multiplyExact(minutesToAdd, 60L), 0L);
    }

    public Duration plusSeconds(long secondsToAdd) {
        return plus(secondsToAdd, 0L);
    }

    public Duration plusMillis(long millisToAdd) {
        return plus(millisToAdd / 1000L, (millisToAdd % 1000L) * NANOS_PER_MILLI);
    }

    public Duration plusNanos(long nanosToAdd) {
        return plus(0L, nanosToAdd);
    }

    private Duration plus(long secondsToAdd, long nanosToAdd) {
        if ((secondsToAdd | nanosToAdd) == 0) return this;
        long epochSec = Math.addExact(seconds, secondsToAdd);
        epochSec = Math.addExact(epochSec, nanosToAdd / NANOS_PER_SECOND);
        nanosToAdd = nanosToAdd % NANOS_PER_SECOND;
        return ofSeconds(epochSec, nanos + nanosToAdd);
    }

    public Duration minus(Duration duration) {
        return duration.seconds == Long.MIN_VALUE
                ? plus(Long.MAX_VALUE, 0L).plus(1L, -duration.nanos)
                : plus(-duration.seconds, -duration.nanos);
    }

    public Duration negated() {
        if (seconds == Long.MIN_VALUE && nanos == 0) throw new ArithmeticException();
        return ofSeconds(-seconds, -nanos);
    }

    public Duration abs() {
        return isNegative() ? negated() : this;
    }

    @Override
    public int compareTo(Duration otherDuration) {
        int cmp = Long.compare(seconds, otherDuration.seconds);
        if (cmp != 0) return cmp;
        return nanos - otherDuration.nanos;
    }

    @Override
    public boolean equals(Object otherDuration) {
        if (this == otherDuration) return true;
        if (otherDuration instanceof Duration) {
            Duration other = (Duration) otherDuration;
            return this.seconds == other.seconds && this.nanos == other.nanos;
        }
        return false;
    }

    @Override
    public int hashCode() {
        return ((int) (seconds ^ (seconds >>> 32))) + (51 * nanos);
    }

    @Override
    public String toString() {
        if (this == ZERO) return "PT0S";
        long effectiveTotalSecs = seconds;
        if (seconds < 0 && nanos > 0) effectiveTotalSecs++;
        long hours = effectiveTotalSecs / 3600L;
        int minutes = (int) ((effectiveTotalSecs % 3600L) / 60L);
        int secs = (int) (effectiveTotalSecs % 60L);
        StringBuilder buf = new StringBuilder(24);
        buf.append("PT");
        if (hours != 0) buf.append(hours).append('H');
        if (minutes != 0) buf.append(minutes).append('M');
        if (secs == 0 && nanos == 0 && buf.length() > 2) return buf.toString();
        if (seconds < 0 && nanos > 0 && secs == 0) buf.append("-0");
        else buf.append(secs);
        if (nanos > 0) {
            int pos = buf.length();
            if (seconds < 0) buf.append(2 * NANOS_PER_SECOND - nanos);
            else buf.append(nanos + NANOS_PER_SECOND);
            while (buf.charAt(buf.length() - 1) == '0') buf.setLength(buf.length() - 1);
            buf.setCharAt(pos, '.');
        }
        buf.append('S');
        return buf.toString();
    }
}
