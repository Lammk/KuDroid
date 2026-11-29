package java.nio.file;

import java.io.File;
import java.net.URI;
import java.net.URISyntaxException;
import java.util.ArrayList;
import java.util.Iterator;
import java.util.NoSuchElementException;

final class UnixPath implements Path {
    static final UnixPath ROOT = new UnixPath("/");
    static final UnixPath EMPTY = new UnixPath("");

    private final String path;
    private final boolean absolute;
    private final String[] segments;

    UnixPath(String raw) {
        if (raw == null) throw new NullPointerException("path");
        int nul = raw.indexOf('\0');
        if (nul >= 0) throw new InvalidPathException(raw, "Nul character not allowed", nul);
        this.path = collapseSlashes(raw);
        this.absolute = this.path.length() > 0 && this.path.charAt(0) == '/';
        this.segments = splitSegments(this.path, this.absolute);
    }

    private static String collapseSlashes(String raw) {
        int len = raw.length();
        if (len == 0) return "";
        StringBuilder sb = new StringBuilder(len);
        boolean prevSlash = false;
        for (int i = 0; i < len; i++) {
            char c = raw.charAt(i);
            if (c == '/') {
                if (!prevSlash) sb.append('/');
                prevSlash = true;
            } else {
                sb.append(c);
                prevSlash = false;
            }
        }
        while (sb.length() > 1 && sb.charAt(sb.length() - 1) == '/') {
            sb.setLength(sb.length() - 1);
        }
        return sb.toString();
    }

    private static String[] splitSegments(String p, boolean abs) {
        if (p.length() == 0) return new String[] { "" };
        if (abs && p.length() == 1) return new String[0];
        int start = abs ? 1 : 0;
        ArrayList<String> list = new ArrayList<String>();
        int pos = start;
        while (pos < p.length()) {
            int slash = p.indexOf('/', pos);
            if (slash < 0) {
                list.add(p.substring(pos));
                break;
            }
            if (slash > pos) list.add(p.substring(pos, slash));
            pos = slash + 1;
        }
        return list.toArray(new String[list.size()]);
    }

    private static UnixPath requireUnixPath(Path other) {
        if (other == null) throw new NullPointerException("other");
        if (other instanceof UnixPath) return (UnixPath) other;
        return new UnixPath(other.toString());
    }

    private boolean isEmptyPath() {
        return path.length() == 0;
    }

    @Override
    public boolean isAbsolute() {
        return absolute;
    }

    @Override
    public Path getRoot() {
        return absolute ? ROOT : null;
    }

    @Override
    public Path getFileName() {
        if (segments.length == 0) return null;
        return new UnixPath(segments[segments.length - 1]);
    }

    @Override
    public Path getParent() {
        if (segments.length == 0) return null;
        if (segments.length == 1) return absolute ? ROOT : null;
        StringBuilder sb = new StringBuilder();
        if (absolute) sb.append('/');
        for (int i = 0; i < segments.length - 1; i++) {
            if (i > 0) sb.append('/');
            sb.append(segments[i]);
        }
        return new UnixPath(sb.toString());
    }

    @Override
    public int getNameCount() {
        return segments.length;
    }

    @Override
    public Path getName(int index) {
        if (index < 0 || index >= segments.length) throw new IllegalArgumentException("index: " + index);
        return new UnixPath(segments[index]);
    }

    @Override
    public Path subpath(int beginIndex, int endIndex) {
        if (beginIndex < 0 || endIndex > segments.length || beginIndex >= endIndex) {
            throw new IllegalArgumentException("subpath(" + beginIndex + ", " + endIndex + ")");
        }
        StringBuilder sb = new StringBuilder();
        for (int i = beginIndex; i < endIndex; i++) {
            if (i > beginIndex) sb.append('/');
            sb.append(segments[i]);
        }
        return new UnixPath(sb.toString());
    }

    @Override
    public boolean startsWith(Path other) {
        UnixPath o = requireUnixPath(other);
        if (absolute != o.absolute) return false;
        if (o.isEmptyPath()) return isEmptyPath();
        if (o.segments.length > segments.length) return false;
        for (int i = 0; i < o.segments.length; i++) {
            if (!segments[i].equals(o.segments[i])) return false;
        }
        return true;
    }

    @Override
    public boolean startsWith(String other) {
        return startsWith(new UnixPath(other));
    }

    @Override
    public boolean endsWith(Path other) {
        UnixPath o = requireUnixPath(other);
        if (o.absolute) return equals(o);
        if (o.isEmptyPath()) return isEmptyPath();
        if (o.segments.length > segments.length) return false;
        int off = segments.length - o.segments.length;
        for (int i = 0; i < o.segments.length; i++) {
            if (!segments[off + i].equals(o.segments[i])) return false;
        }
        return true;
    }

    @Override
    public boolean endsWith(String other) {
        return endsWith(new UnixPath(other));
    }

    @Override
    public Path normalize() {
        if (isEmptyPath() || (absolute && segments.length == 0)) return this;
        ArrayList<String> stack = new ArrayList<String>(segments.length);
        for (int i = 0; i < segments.length; i++) {
            String seg = segments[i];
            if (seg.length() == 0 || ".".equals(seg)) continue;
            if ("..".equals(seg)) {
                int last = stack.size() - 1;
                if (last >= 0 && !"..".equals(stack.get(last))) {
                    stack.remove(last);
                } else if (!absolute) {
                    stack.add("..");
                }
            } else {
                stack.add(seg);
            }
        }
        if (stack.isEmpty()) return absolute ? ROOT : EMPTY;
        StringBuilder sb = new StringBuilder();
        if (absolute) sb.append('/');
        for (int i = 0; i < stack.size(); i++) {
            if (i > 0) sb.append('/');
            sb.append(stack.get(i));
        }
        return new UnixPath(sb.toString());
    }

    @Override
    public Path resolve(Path other) {
        UnixPath o = requireUnixPath(other);
        if (o.absolute) return o;
        if (o.isEmptyPath()) return this;
        if (isEmptyPath()) return o;
        if (absolute && segments.length == 0) return new UnixPath("/" + o.path);
        return new UnixPath(path + "/" + o.path);
    }

    @Override
    public Path resolve(String other) {
        return resolve(new UnixPath(other));
    }

    @Override
    public Path resolveSibling(Path other) {
        if (other == null) throw new NullPointerException("other");
        Path parent = getParent();
        return parent == null ? other : parent.resolve(other);
    }

    @Override
    public Path resolveSibling(String other) {
        return resolveSibling(new UnixPath(other));
    }

    @Override
    public Path relativize(Path other) {
        UnixPath o = requireUnixPath(other);
        if (absolute != o.absolute) {
            throw new IllegalArgumentException("'other' is different type of Path");
        }
        if (equals(o)) return EMPTY;
        if (isEmptyPath()) return o;
        int n = segments.length;
        int m = o.isEmptyPath() ? 0 : o.segments.length;
        int common = 0;
        while (common < n && common < m && segments[common].equals(o.segments[common])) {
            common++;
        }
        StringBuilder sb = new StringBuilder();
        for (int i = common; i < n; i++) {
            if (sb.length() > 0) sb.append('/');
            sb.append("..");
        }
        for (int i = common; i < m; i++) {
            if (sb.length() > 0) sb.append('/');
            sb.append(o.segments[i]);
        }
        return sb.length() == 0 ? EMPTY : new UnixPath(sb.toString());
    }

    @Override
    public URI toUri() {
        String abs = toAbsolutePath().toString();
        try {
            return new URI("file", null, abs, null);
        } catch (URISyntaxException e) {
            throw new IllegalStateException(e);
        }
    }

    @Override
    public Path toAbsolutePath() {
        if (absolute) return this;
        String userDir = System.getProperty("user.dir", "/");
        if (userDir == null || userDir.length() == 0) userDir = "/";
        return new UnixPath(userDir).resolve(this);
    }

    @Override
    public File toFile() {
        return new File(path);
    }

    @Override
    public Iterator<Path> iterator() {
        return new Iterator<Path>() {
            private int idx = 0;
            @Override public boolean hasNext() { return idx < segments.length; }
            @Override public Path next() {
                if (idx >= segments.length) throw new NoSuchElementException();
                return new UnixPath(segments[idx++]);
            }
            @Override public void remove() { throw new UnsupportedOperationException(); }
        };
    }

    @Override
    public int compareTo(Path other) {
        return path.compareTo(requireUnixPath(other).path);
    }

    @Override
    public boolean equals(Object other) {
        return (other instanceof UnixPath) && path.equals(((UnixPath) other).path);
    }

    @Override
    public int hashCode() {
        return path.hashCode();
    }

    @Override
    public String toString() {
        return path;
    }
}
