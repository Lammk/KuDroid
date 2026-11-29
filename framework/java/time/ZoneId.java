package java.time;

import java.io.Serializable;

public abstract class ZoneId implements Serializable {
    ZoneId() {}

    public static ZoneId systemDefault() {
        java.util.TimeZone tz = java.util.TimeZone.getDefault();
        if (tz != null) {
            String id = tz.getID();
            if (id != null && id.length() > 0) {
                return of(id);
            }
            int offsetMillis = tz.getRawOffset();
            return ZoneOffset.ofTotalSeconds(offsetMillis / 1000);
        }
        return ZoneOffset.UTC;
    }

    public static ZoneId of(String zoneId) {
        if (zoneId == null) throw new NullPointerException("zoneId");
        if ("Z".equals(zoneId) || "UTC".equals(zoneId) || "GMT".equals(zoneId) || "UT".equals(zoneId)) {
            return ZoneOffset.UTC;
        }
        if (zoneId.startsWith("+") || zoneId.startsWith("-")) {
            return ZoneOffset.of(zoneId);
        }
        if (zoneId.startsWith("UTC+") || zoneId.startsWith("UTC-")) {
            return ZoneOffset.of(zoneId.substring(3));
        }
        if (zoneId.startsWith("GMT+") || zoneId.startsWith("GMT-")) {
            return ZoneOffset.of(zoneId.substring(3));
        }
        return new ZoneRegion(zoneId);
    }

    ZoneOffset offsetForEpochSecond(long epochSecond) {
        if (this instanceof ZoneOffset) {
            return (ZoneOffset) this;
        }
        java.util.TimeZone tz = java.util.TimeZone.getTimeZone(getId());
        if (tz != null) {
            long ms = epochSecond * 1000L;
            return ZoneOffset.ofTotalSeconds(tz.getOffset(ms) / 1000);
        }
        return ZoneOffset.UTC;
    }

    public abstract String getId();

    @Override
    public boolean equals(Object obj) {
        if (this == obj) return true;
        if (obj instanceof ZoneId) {
            return getId().equals(((ZoneId) obj).getId());
        }
        return false;
    }

    @Override
    public int hashCode() {
        return getId().hashCode();
    }

    @Override
    public String toString() {
        return getId();
    }

    private static final class ZoneRegion extends ZoneId {
        private final String id;

        ZoneRegion(String id) {
            this.id = id;
        }

        @Override
        public String getId() {
            return id;
        }
    }
}
