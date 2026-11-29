package java.nio.file;

import java.net.URI;

public final class Paths {
    private Paths() {}

    public static Path get(String first, String... more) {
        if (first == null) throw new NullPointerException("first");
        if (more == null || more.length == 0) {
            return new UnixPath(first);
        }
        StringBuilder sb = new StringBuilder(first);
        for (int i = 0; i < more.length; i++) {
            String segment = more[i];
            if (segment == null) throw new NullPointerException("more[" + i + "]");
            if (segment.length() == 0) continue;
            if (sb.length() > 0 && sb.charAt(sb.length() - 1) != '/' && segment.charAt(0) != '/') {
                sb.append('/');
            }
            sb.append(segment);
        }
        return new UnixPath(sb.toString());
    }

    public static Path get(URI uri) {
        if (uri == null) throw new NullPointerException("uri");
        String scheme = uri.getScheme();
        if (scheme == null || !"file".equalsIgnoreCase(scheme)) {
            throw new IllegalArgumentException("URI scheme is not 'file': " + scheme);
        }
        String p = uri.getPath();
        if (p == null) throw new IllegalArgumentException("URI has no path: " + uri);
        return new UnixPath(p);
    }
}
