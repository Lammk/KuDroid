package java.time;

import java.time.temporal.Temporal;
import java.time.temporal.TemporalAccessor;
import java.time.temporal.TemporalAdjuster;

public enum Month implements TemporalAccessor, TemporalAdjuster {
    JANUARY,
    FEBRUARY,
    MARCH,
    APRIL,
    MAY,
    JUNE,
    JULY,
    AUGUST,
    SEPTEMBER,
    OCTOBER,
    NOVEMBER,
    DECEMBER;

    private static final Month[] ENUMS = values();

    public static Month of(int month) {
        if (month < 1 || month > 12) {
            throw new DateTimeException("Invalid value for MonthOfYear: " + month);
        }
        return ENUMS[month - 1];
    }

    public int getValue() {
        return ordinal() + 1;
    }

    public Month plus(long months) {
        int amount = (int) (months % 12);
        return ENUMS[(ordinal() + amount + 12) % 12];
    }

    public Month minus(long months) {
        return plus(-(months % 12));
    }

    public int length(boolean leapYear) {
        switch (this) {
            case FEBRUARY: return leapYear ? 29 : 28;
            case APRIL:
            case JUNE:
            case SEPTEMBER:
            case NOVEMBER: return 30;
            default: return 31;
        }
    }

    public int minLength() {
        switch (this) {
            case FEBRUARY: return 28;
            case APRIL:
            case JUNE:
            case SEPTEMBER:
            case NOVEMBER: return 30;
            default: return 31;
        }
    }

    public int maxLength() {
        switch (this) {
            case FEBRUARY: return 29;
            case APRIL:
            case JUNE:
            case SEPTEMBER:
            case NOVEMBER: return 30;
            default: return 31;
        }
    }

    @Override
    public Temporal adjustInto(Temporal temporal) {
        if (temporal instanceof LocalDate) {
            return ((LocalDate) temporal).withMonth(getValue());
        }
        if (temporal instanceof LocalDateTime) {
            return ((LocalDateTime) temporal).withMonth(getValue());
        }
        if (temporal instanceof ZonedDateTime) {
            ZonedDateTime zdt = (ZonedDateTime) temporal;
            return ZonedDateTime.of(zdt.toLocalDateTime().withMonth(getValue()), zdt.getZone());
        }
        throw new DateTimeException("Unsupported temporal for Month: " + temporal);
    }
}
