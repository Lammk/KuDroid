package java.nio.file;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.io.RandomAccessFile;
import java.nio.channels.SeekableByteChannel;
import java.nio.file.attribute.BasicFileAttributes;
import java.nio.file.attribute.FileTime;

public final class Files {
    private Files() {}

    public static boolean exists(Path path, LinkOption... options) {
        if (path == null) throw new NullPointerException("path");
        return path.toFile().exists();
    }

    public static boolean notExists(Path path, LinkOption... options) {
        return !exists(path, options);
    }

    public static boolean isDirectory(Path path, LinkOption... options) {
        if (path == null) throw new NullPointerException("path");
        return path.toFile().isDirectory();
    }

    public static boolean isRegularFile(Path path, LinkOption... options) {
        if (path == null) throw new NullPointerException("path");
        return path.toFile().isFile();
    }

    public static boolean isSymbolicLink(Path path) {
        if (path == null) throw new NullPointerException("path");
        return false;
    }

    public static boolean isReadable(Path path) {
        if (path == null) throw new NullPointerException("path");
        return path.toFile().canRead();
    }

    public static boolean isWritable(Path path) {
        if (path == null) throw new NullPointerException("path");
        return path.toFile().canWrite();
    }

    public static boolean isExecutable(Path path) {
        if (path == null) throw new NullPointerException("path");
        return path.toFile().canExecute();
    }

    public static long size(Path path) throws IOException {
        if (path == null) throw new NullPointerException("path");
        File f = path.toFile();
        if (!f.exists()) throw new NoSuchFileException(f.getPath());
        return f.length();
    }

    public static FileTime getLastModifiedTime(Path path, LinkOption... options) throws IOException {
        if (path == null) throw new NullPointerException("path");
        File f = path.toFile();
        if (!f.exists()) throw new NoSuchFileException(f.getPath());
        return FileTime.fromMillis(f.lastModified());
    }

    public static Path readSymbolicLink(Path link) throws IOException {
        if (link == null) throw new NullPointerException("link");
        File f = link.toFile();
        if (!f.exists()) throw new NoSuchFileException(f.getPath());
        throw new NotLinkException(f.getPath());
    }

    @SuppressWarnings("unchecked")
    public static <A extends BasicFileAttributes> A readAttributes(
            Path path, Class<A> type, LinkOption... options) throws IOException {
        if (path == null) throw new NullPointerException("path");
        if (type == null) throw new NullPointerException("type");
        if (!type.isAssignableFrom(SimpleBasicFileAttributes.class)) {
            throw new UnsupportedOperationException("Unsupported attributes type: " + type.getName());
        }
        File f = path.toFile();
        if (!f.exists()) throw new NoSuchFileException(f.getPath());
        return (A) new SimpleBasicFileAttributes(f);
    }

    public static Path move(Path source, Path target, CopyOption... options) throws IOException {
        if (source == null) throw new NullPointerException("source");
        if (target == null) throw new NullPointerException("target");
        boolean replaceExisting = false;
        boolean atomicMove = false;
        if (options != null) {
            for (CopyOption opt : options) {
                if (opt == StandardCopyOption.REPLACE_EXISTING) replaceExisting = true;
                else if (opt == StandardCopyOption.ATOMIC_MOVE) atomicMove = true;
            }
        }
        File src = source.toFile();
        File dst = target.toFile();
        if (!src.exists()) throw new NoSuchFileException(src.getPath());
        if (src.equals(dst)) return target;
        if (dst.exists()) {
            if (!replaceExisting && !atomicMove) {
                throw new FileAlreadyExistsException(dst.getPath());
            }
            if (dst.isDirectory()) {
                String[] children = dst.list();
                if (children != null && children.length > 0) {
                    throw new DirectoryNotEmptyException(dst.getPath());
                }
            }
        }
        if (src.renameTo(dst)) return target;
        if ((replaceExisting || atomicMove) && dst.exists() && dst.delete() && src.renameTo(dst)) {
            return target;
        }
        if (atomicMove) {
            throw new AtomicMoveNotSupportedException(src.getPath(), dst.getPath(), "Atomic move failed");
        }
        copyFile(src, dst);
        if (!src.delete()) {
            throw new IOException("Failed to remove source after move: " + src.getPath());
        }
        return target;
    }

    public static Path copy(Path source, Path target, CopyOption... options) throws IOException {
        if (source == null) throw new NullPointerException("source");
        if (target == null) throw new NullPointerException("target");
        boolean replaceExisting = false;
        if (options != null) {
            for (CopyOption opt : options) {
                if (opt == StandardCopyOption.REPLACE_EXISTING) replaceExisting = true;
            }
        }
        File src = source.toFile();
        File dst = target.toFile();
        if (!src.exists()) throw new NoSuchFileException(src.getPath());
        if (dst.exists() && !replaceExisting) throw new FileAlreadyExistsException(dst.getPath());
        if (src.isDirectory()) {
            if (!dst.exists() && !dst.mkdir()) {
                throw new IOException("Failed to create directory: " + dst.getPath());
            }
            return target;
        }
        copyFile(src, dst);
        return target;
    }

    public static long copy(InputStream in, Path target, CopyOption... options) throws IOException {
        if (in == null) throw new NullPointerException("in");
        if (target == null) throw new NullPointerException("target");
        boolean replaceExisting = false;
        if (options != null) {
            for (CopyOption opt : options) {
                if (opt == StandardCopyOption.REPLACE_EXISTING) replaceExisting = true;
            }
        }
        File dst = target.toFile();
        if (dst.exists() && !replaceExisting) throw new FileAlreadyExistsException(dst.getPath());
        long total = 0L;
        FileOutputStream out = new FileOutputStream(dst);
        try {
            byte[] buf = new byte[8192];
            int n;
            while ((n = in.read(buf)) >= 0) {
                out.write(buf, 0, n);
                total += n;
            }
        } finally {
            out.close();
        }
        return total;
    }

    public static long copy(Path source, OutputStream out) throws IOException {
        if (source == null) throw new NullPointerException("source");
        if (out == null) throw new NullPointerException("out");
        File src = source.toFile();
        if (!src.exists()) throw new NoSuchFileException(src.getPath());
        long total = 0L;
        FileInputStream in = new FileInputStream(src);
        try {
            byte[] buf = new byte[8192];
            int n;
            while ((n = in.read(buf)) >= 0) {
                out.write(buf, 0, n);
                total += n;
            }
        } finally {
            in.close();
        }
        return total;
    }

    private static void copyFile(File src, File dst) throws IOException {
        FileInputStream in = new FileInputStream(src);
        try {
            FileOutputStream out = new FileOutputStream(dst);
            try {
                byte[] buf = new byte[8192];
                int n;
                while ((n = in.read(buf)) >= 0) {
                    out.write(buf, 0, n);
                }
            } finally {
                out.close();
            }
        } finally {
            in.close();
        }
    }

    public static void delete(Path path) throws IOException {
        if (path == null) throw new NullPointerException("path");
        File f = path.toFile();
        if (!f.exists()) throw new NoSuchFileException(f.getPath());
        if (f.isDirectory()) {
            String[] children = f.list();
            if (children != null && children.length > 0) {
                throw new DirectoryNotEmptyException(f.getPath());
            }
        }
        if (!f.delete()) throw new IOException("Failed to delete: " + f.getPath());
    }

    public static boolean deleteIfExists(Path path) throws IOException {
        if (path == null) throw new NullPointerException("path");
        File f = path.toFile();
        if (!f.exists()) return false;
        delete(path);
        return true;
    }

    public static Path createFile(Path path) throws IOException {
        if (path == null) throw new NullPointerException("path");
        File f = path.toFile();
        if (f.exists()) throw new FileAlreadyExistsException(f.getPath());
        if (!f.createNewFile()) throw new FileAlreadyExistsException(f.getPath());
        return path;
    }

    public static Path createDirectory(Path dir) throws IOException {
        if (dir == null) throw new NullPointerException("dir");
        File f = dir.toFile();
        if (f.exists()) throw new FileAlreadyExistsException(f.getPath());
        if (!f.mkdir()) throw new IOException("Failed to create directory: " + f.getPath());
        return dir;
    }

    public static Path createDirectories(Path dir) throws IOException {
        if (dir == null) throw new NullPointerException("dir");
        File f = dir.toFile();
        if (f.exists()) {
            if (!f.isDirectory()) throw new FileAlreadyExistsException(f.getPath());
            return dir;
        }
        if (!f.mkdirs() && !f.isDirectory()) {
            throw new IOException("Failed to create directories: " + f.getPath());
        }
        return dir;
    }

    public static InputStream newInputStream(Path path, OpenOption... options) throws IOException {
        if (path == null) throw new NullPointerException("path");
        File f = path.toFile();
        if (!f.exists()) throw new NoSuchFileException(f.getPath());
        return new FileInputStream(f);
    }

    public static OutputStream newOutputStream(Path path, OpenOption... options) throws IOException {
        if (path == null) throw new NullPointerException("path");
        boolean append = false;
        boolean createNew = false;
        if (options != null) {
            for (OpenOption opt : options) {
                if (opt == StandardOpenOption.APPEND) append = true;
                else if (opt == StandardOpenOption.CREATE_NEW) createNew = true;
            }
        }
        File f = path.toFile();
        if (createNew && f.exists()) throw new FileAlreadyExistsException(f.getPath());
        return new FileOutputStream(f, append);
    }

    public static SeekableByteChannel newByteChannel(Path path, OpenOption... options) throws IOException {
        if (path == null) throw new NullPointerException("path");
        boolean read = false;
        boolean write = false;
        boolean append = false;
        boolean truncate = false;
        boolean create = false;
        boolean createNew = false;
        boolean sync = false;
        boolean dsync = false;
        if (options != null) {
            for (OpenOption opt : options) {
                if (opt == StandardOpenOption.READ) read = true;
                else if (opt == StandardOpenOption.WRITE) write = true;
                else if (opt == StandardOpenOption.APPEND) append = true;
                else if (opt == StandardOpenOption.TRUNCATE_EXISTING) truncate = true;
                else if (opt == StandardOpenOption.CREATE) create = true;
                else if (opt == StandardOpenOption.CREATE_NEW) createNew = true;
                else if (opt == StandardOpenOption.SYNC) sync = true;
                else if (opt == StandardOpenOption.DSYNC) dsync = true;
            }
        }
        if (!read && !write && !append) read = true;
        File f = path.toFile();
        if (write || append) {
            if (createNew) {
                if (f.exists()) throw new FileAlreadyExistsException(f.getPath());
            } else if (!create && !f.exists()) {
                throw new NoSuchFileException(f.getPath());
            }
            String mode = sync ? "rws" : dsync ? "rwd" : "rw";
            RandomAccessFile raf = new RandomAccessFile(f, mode);
            if (truncate && !append) {
                raf.setLength(0L);
            }
            if (append) {
                raf.seek(raf.length());
            }
            return raf.getChannel();
        }
        if (!f.exists()) throw new NoSuchFileException(f.getPath());
        return new RandomAccessFile(f, "r").getChannel();
    }

    public static byte[] readAllBytes(Path path) throws IOException {
        InputStream in = newInputStream(path);
        try {
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] buf = new byte[8192];
            int n;
            while ((n = in.read(buf)) >= 0) out.write(buf, 0, n);
            return out.toByteArray();
        } finally {
            in.close();
        }
    }

    public static Path write(Path path, byte[] bytes, OpenOption... options) throws IOException {
        if (bytes == null) throw new NullPointerException("bytes");
        OutputStream out = newOutputStream(path, options);
        try {
            out.write(bytes);
        } finally {
            out.close();
        }
        return path;
    }

    private static final class SimpleBasicFileAttributes implements BasicFileAttributes {
        private final FileTime modified;
        private final boolean regularFile;
        private final boolean directory;
        private final long size;
        private final String key;

        SimpleBasicFileAttributes(File f) {
            this.modified = FileTime.fromMillis(f.lastModified());
            this.regularFile = f.isFile();
            this.directory = f.isDirectory();
            this.size = f.length();
            this.key = f.getAbsolutePath();
        }

        @Override public FileTime lastModifiedTime() { return modified; }
        @Override public FileTime lastAccessTime() { return modified; }
        @Override public FileTime creationTime() { return modified; }
        @Override public boolean isRegularFile() { return regularFile; }
        @Override public boolean isDirectory() { return directory; }
        @Override public boolean isSymbolicLink() { return false; }
        @Override public boolean isOther() { return !regularFile && !directory; }
        @Override public long size() { return size; }
        @Override public Object fileKey() { return key; }
    }
}
