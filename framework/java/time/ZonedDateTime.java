package java.time;

import java.io.Serializable;
import java.time.chrono.ChronoZonedDateTime;
import java.time.format.DateTimeFormatter;
import java.time.temporal.ChronoUnit;
import java.time.temporal.Temporal;
import java.time.temporal.TemporalUnit;

public final class ZonedDateTime implements ChronoZonedDateTime<LocalDate>, Serializable {
    private final LocalDateTime dateTime;
    private final ZoneOffset offset;
    private final ZoneId zone;

    private ZonedDateTime(LocalDateTime dateTime, ZoneOffset offset, ZoneId zone) {
        this.dateTime = dateTime;
        this.offset = offset;
        this.zone = zone;
    }

    public static ZonedDateTime now() {
        return now(ZoneId.systemDefault());
    }

    public static ZonedDateTime now(ZoneId zone) {
        return ofInstant(Instant.now(), zone);
    }

    public static ZonedDateTime of(LocalDate date, LocalTime time, ZoneId zone) {
        return of(LocalDateTime.of(date, time), zone);
    }

    public static ZonedDateTime of(LocalDateTime localDateTime, ZoneId zone) {
        if (localDateTime == null) throw new NullPointerException("localDateTime");
        if (zone == null) throw new NullPointerException("zone");
        long approxEpoch = localDateTime.toEpochSecond(ZoneOffset.UTC);
        ZoneOffset offset = zone.offsetForEpochSecond(approxEpoch);
        // Refine offset with the approximate UTC instant.
        offset = zone.offsetForEpochSecond(approxEpoch - offset.getTotalSeconds());
        return new ZonedDateTime(localDateTime, offset, zone);
    }

    public static ZonedDateTime of(int year, int month, int dayOfMonth,
            int hour, int minute, int second, int nanoOfSecond, ZoneId zone) {
        return of(LocalDateTime.of(year, month, dayOfMonth, hour, minute, second, nanoOfSecond), zone);
    }

    public static ZonedDateTime ofInstant(Instant instant, ZoneId zone) {
        if (instant == null) throw new NullPointerException("instant");
        if (zone == null) throw new NullPointerException("zone");
        ZoneOffset offset = zone.offsetForEpochSecond(instant.getEpochSecond());
        LocalDateTime ldt = LocalDateTime.ofEpochSecond(instant.getEpochSecond(), instant.getNano(), offset);
        return new ZonedDateTime(ldt, offset, zone);
    }

    @Override public LocalDateTime toLocalDateTime() { return dateTime; }
    @Override public LocalDate toLocalDate() { return dateTime.toLocalDate(); }
    @Override public LocalTime toLocalTime() { return dateTime.toLocalTime(); }
    @Override public ZoneOffset getOffset() { return offset; }
    @Override public ZoneId getZone() { return zone; }

    public int getYear() { return dateTime.getYear(); }
    public int getMonthValue() { return dateTime.getMonthValue(); }
    public Month getMonth() { return dateTime.getMonth(); }
    public int getDayOfMonth() { return dateTime.getDayOfMonth(); }
    public int getDayOfYear() { return dateTime.getDayOfYear(); }
    public DayOfWeek getDayOfWeek() { return dateTime.getDayOfWeek(); }
    public int getHour() { return dateTime.getHour(); }
    public int getMinute() { return dateTime.getMinute(); }
    public int getSecond() { return dateTime.getSecond(); }
    public int getNano() { return dateTime.getNano(); }

    public ZonedDateTime plusYears(long years) { return of(dateTime.plusYears(years), zone); }
    public ZonedDateTime plusMonths(long months) { return of(dateTime.plusMonths(months), zone); }
    public ZonedDateTime plusWeeks(long weeks) { return of(dateTime.plusWeeks(weeks), zone); }
    public ZonedDateTime plusDays(long days) { return of(dateTime.plusDays(days), zone); }
    public ZonedDateTime plusHours(long hours) { return ofInstant(toInstant().plusSeconds(Math.multiplyExact(hours, 3600L)), zone); }
    public ZonedDateTime plusMinutes(long minutes) { return ofInstant(toInstant().plusSeconds(Math.multiplyExact(minutes, 60L)), zone); }
    public ZonedDateTime plusSeconds(long seconds) { return ofInstant(toInstant().plusSeconds(seconds), zone); }
    public ZonedDateTime plusNanos(long nanos) { return ofInstant(toInstant().plusNanos(nanos), zone); }

    public ZonedDateTime minusYears(long years) { return of(dateTime.minusYears(years), zone); }
    public ZonedDateTime minusMonths(long months) { return of(dateTime.minusMonths(months), zone); }
    public ZonedDateTime minusWeeks(long weeks) { return of(dateTime.minusWeeks(weeks), zone); }
    public ZonedDateTime minusDays(long days) { return of(dateTime.minusDays(days), zone); }
    public ZonedDateTime minusHours(long hours) { return ofInstant(toInstant().minusSeconds(Math.multiplyExact(hours, 3600L)), zone); }
    public ZonedDateTime minusMinutes(long minutes) { return ofInstant(toInstant().minusSeconds(Math.multiplyExact(minutes, 60L)), zone); }
    public ZonedDateTime minusSeconds(long seconds) { return ofInstant(toInstant().minusSeconds(seconds), zone); }
    public ZonedDateTime minusNanos(long nanos) { return ofInstant(toInstant().minusNanos(nanos), zone); }

    public ZonedDateTime withZoneSameInstant(ZoneId newZone) {
        if (newZone == null) throw new NullPointerException("zone");
        return zone.equals(newZone) ? this : ofInstant(toInstant(), newZone);
    }

    public ZonedDateTime withZoneSameLocal(ZoneId newZone) {
        if (newZone == null) throw new NullPointerException("zone");
        return zone.equals(newZone) ? this : of(dateTime, newZone);
    }

    @Override
    public ZonedDateTime plus(long amountToAdd, TemporalUnit unit) {
        if (unit instanceof ChronoUnit) {
            if (((ChronoUnit) unit).isDateBased()) {
                return of(dateTime.plus(amountToAdd, unit), zone);
            }
            return ofInstant(toInstant().plus(amountToAdd, unit), zone);
        }
        return unit.addTo(this, amountToAdd);
    }

    @Override
    public ZonedDateTime minus(long amountToSubtract, TemporalUnit unit) {
        return amountToSubtract == Long.MIN_VALUE
                ? plus(Long.MAX_VALUE, unit).plus(1L, unit)
                : plus(-amountToSubtract, unit);
    }

    @Override
    public long until(Temporal endExclusive, TemporalUnit unit) {
        ZonedDateTime end;
        if (endExclusive instanceof ZonedDateTime) {
            end = ((ZonedDateTime) endExclusive).withZoneSameInstant(zone);
        } else if (endExclusive instanceof Instant) {
            end = ofInstant((Instant) endExclusive, zone);
        } else {
            throw new DateTimeException("Cannot convert to ZonedDateTime: " + endExclusive);
        }
        if (unit instanceof ChronoUnit) {
            if (((ChronoUnit) unit).isDateBased()) {
                return dateTime.until(end.dateTime, unit);
            }
            return toInstant().until(end.toInstant(), unit);
        }
        return unit.between(this, end);
    }

    public String format(DateTimeFormatter formatter) {
        if (formatter == null) throw new NullPointerException("formatter");
        return formatter.format(this);
    }

    @Override
    public boolean equals(Object obj) {
        if (this == obj) return true;
        if (obj instanceof ZonedDateTime) {
            ZonedDateTime o = (ZonedDateTime) obj;
            return dateTime.equals(o.dateTime) && offset.equals(o.offset) && zone.equals(o.zone);
        }
        return false;
    }

    @Override
    public int hashCode() {
        return dateTime.hashCode() ^ offset.hashCode() ^ Integer.rotateLeft(zone.hashCode(), 3);
    }

    @Override
    public String toString() {
        String str = dateTime.toString() + offset.toString();
        if (!offset.equals(zone)) {
            str = str + '[' + zone.toString() + ']';
        }
        return str;
    }
}
