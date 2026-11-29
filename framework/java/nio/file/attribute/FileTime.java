package java.nio.file.attribute;

import java.time.Instant;
import java.util.concurrent.TimeUnit;

public final class FileTime implements Comparable<FileTime> {
    private final long millis;
    private final Instant instant;

    private FileTime(long millis, Instant instant) {
        this.millis = millis;
        this.instant = instant;
    }

    public static FileTime from(long value, TimeUnit unit) {
        if (unit == null) throw new NullPointerException("unit");
        long ms = unit.toMillis(value);
        return new FileTime(ms, null);
    }

    public static FileTime fromMillis(long value) {
        return new FileTime(value, null);
    }

    public static FileTime from(Instant instant) {
        if (instant == null) throw new NullPointerException("instant");
        return new FileTime(instant.toEpochMilli(), instant);
    }

    public long to(TimeUnit unit) {
        if (unit == null) throw new NullPointerException("unit");
        return unit.convert(millis, TimeUnit.MILLISECONDS);
    }

    public long toMillis() {
        return millis;
    }

    public Instant toInstant() {
        return instant != null ? instant : Instant.ofEpochMilli(millis);
    }

    @Override
    public int compareTo(FileTime other) {
        if (other == null) throw new NullPointerException("other");
        return toInstant().compareTo(other.toInstant());
    }

    @Override
    public boolean equals(Object obj) {
        return (obj instanceof FileTime) && compareTo((FileTime) obj) == 0;
    }

    @Override
    public int hashCode() {
        return toInstant().hashCode();
    }

    @Override
    public String toString() {
        return toInstant().toString();
    }
}
