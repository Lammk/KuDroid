package java.time.temporal;

import java.time.Duration;

public enum ChronoUnit implements TemporalUnit {
    NANOS("Nanos", Duration.ofNanos(1L), false, true),
    MICROS("Micros", Duration.ofNanos(1000L), false, true),
    MILLIS("Millis", Duration.ofNanos(1000000L), false, true),
    SECONDS("Seconds", Duration.ofSeconds(1L), false, true),
    MINUTES("Minutes", Duration.ofSeconds(60L), false, true),
    HOURS("Hours", Duration.ofSeconds(3600L), false, true),
    HALF_DAYS("HalfDays", Duration.ofSeconds(43200L), false, true),
    DAYS("Days", Duration.ofSeconds(86400L), true, false),
    WEEKS("Weeks", Duration.ofSeconds(7L * 86400L), true, false),
    MONTHS("Months", Duration.ofSeconds(31556952L / 12L), true, false),
    YEARS("Years", Duration.ofSeconds(31556952L), true, false),
    DECADES("Decades", Duration.ofSeconds(31556952L * 10L), true, false),
    CENTURIES("Centuries", Duration.ofSeconds(31556952L * 100L), true, false),
    MILLENNIA("Millennia", Duration.ofSeconds(31556952L * 1000L), true, false),
    ERAS("Eras", Duration.ofSeconds(31556952L * 1000000000L), true, false),
    FOREVER("Forever", Duration.ofSeconds(Long.MAX_VALUE, 999999999L), false, false);

    private final String name;
    private final Duration duration;
    private final boolean dateBased;
    private final boolean timeBased;

    ChronoUnit(String name, Duration duration, boolean dateBased, boolean timeBased) {
        this.name = name;
        this.duration = duration;
        this.dateBased = dateBased;
        this.timeBased = timeBased;
    }

    @Override public Duration getDuration() { return duration; }
    @Override public boolean isDurationEstimated() { return ordinal() >= DAYS.ordinal(); }
    @Override public boolean isDateBased() { return dateBased; }
    @Override public boolean isTimeBased() { return timeBased; }

    @SuppressWarnings("unchecked")
    @Override
    public <R extends Temporal> R addTo(R temporal, long amount) {
        return (R) temporal.plus(amount, this);
    }

    @Override
    public long between(Temporal temporal1Inclusive, Temporal temporal2Exclusive) {
        return temporal1Inclusive.until(temporal2Exclusive, this);
    }

    @Override
    public String toString() {
        return name;
    }
}
