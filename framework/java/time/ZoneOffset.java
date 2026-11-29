package java.time;

public final class ZoneOffset extends ZoneId implements Comparable<ZoneOffset> {
    public static final ZoneOffset UTC = new ZoneOffset(0);
    public static final ZoneOffset MIN = new ZoneOffset(-18 * 3600);
    public static final ZoneOffset MAX = new ZoneOffset(18 * 3600);

    private final int totalSeconds;
    private final String id;

    private ZoneOffset(int totalSeconds) {
        this.totalSeconds = totalSeconds;
        this.id = buildId(totalSeconds);
    }

    private static String buildId(int totalSeconds) {
        if (totalSeconds == 0) return "Z";
        int abs = Math.abs(totalSeconds);
        int hours = abs / 3600;
        int minutes = (abs / 60) % 60;
        int seconds = abs % 60;
        StringBuilder sb = new StringBuilder(totalSeconds < 0 ? "-" : "+");
        if (hours < 10) sb.append('0');
        sb.append(hours).append(':');
        if (minutes < 10) sb.append('0');
        sb.append(minutes);
        if (seconds != 0) {
            sb.append(':');
            if (seconds < 10) sb.append('0');
            sb.append(seconds);
        }
        return sb.toString();
    }

    public static ZoneOffset ofTotalSeconds(int totalSeconds) {
        if (totalSeconds == 0) return UTC;
        if (totalSeconds < -18 * 3600 || totalSeconds > 18 * 3600) {
            throw new IllegalArgumentException("Zone offset out of range: " + totalSeconds);
        }
        return new ZoneOffset(totalSeconds);
    }

    public static ZoneOffset ofHours(int hours) {
        return ofHoursMinutesSeconds(hours, 0, 0);
    }

    public static ZoneOffset ofHoursMinutes(int hours, int minutes) {
        return ofHoursMinutesSeconds(hours, minutes, 0);
    }

    public static ZoneOffset ofHoursMinutesSeconds(int hours, int minutes, int seconds) {
        int total = hours * 3600 + minutes * 60 + seconds;
        return ofTotalSeconds(total);
    }

    public static ZoneOffset of(String offsetId) {
        if (offsetId == null) throw new NullPointerException("offsetId");
        if ("Z".equals(offsetId) || "z".equals(offsetId)) return UTC;
        int sign = 1;
        int idx = 0;
        if (offsetId.startsWith("+")) {
            idx = 1;
        } else if (offsetId.startsWith("-")) {
            sign = -1;
            idx = 1;
        }
        String body = offsetId.substring(idx);
        String[] parts = body.split(":");
        try {
            int h = 0, m = 0, s = 0;
            if (parts.length == 1) {
                if (body.length() <= 2) {
                    h = Integer.parseInt(body);
                } else if (body.length() == 4) {
                    h = Integer.parseInt(body.substring(0, 2));
                    m = Integer.parseInt(body.substring(2, 4));
                } else if (body.length() == 6) {
                    h = Integer.parseInt(body.substring(0, 2));
                    m = Integer.parseInt(body.substring(2, 4));
                    s = Integer.parseInt(body.substring(4, 6));
                }
            } else {
                h = Integer.parseInt(parts[0]);
                m = parts.length > 1 ? Integer.parseInt(parts[1]) : 0;
                s = parts.length > 2 ? Integer.parseInt(parts[2]) : 0;
            }
            return ofTotalSeconds(sign * (h * 3600 + m * 60 + s));
        } catch (NumberFormatException e) {
            throw new IllegalArgumentException("Invalid zone offset: " + offsetId, e);
        }
    }

    public int getTotalSeconds() {
        return totalSeconds;
    }

    @Override
    public String getId() {
        return id;
    }

    @Override
    public int compareTo(ZoneOffset other) {
        return other.totalSeconds - this.totalSeconds;
    }

    @Override
    public boolean equals(Object obj) {
        if (this == obj) return true;
        if (obj instanceof ZoneOffset) {
            return totalSeconds == ((ZoneOffset) obj).totalSeconds;
        }
        return false;
    }

    @Override
    public int hashCode() {
        return totalSeconds;
    }
}
