package android.media;

import android.content.Context;
import android.graphics.Bitmap;
import android.net.Uri;
import java.io.FileDescriptor;
import java.util.Map;

public class MediaMetadataRetriever implements AutoCloseable {
    public static final int METADATA_KEY_CD_TRACK_NUMBER = 0;
    public static final int METADATA_KEY_ALBUM = 1;
    public static final int METADATA_KEY_ARTIST = 2;
    public static final int METADATA_KEY_AUTHOR = 3;
    public static final int METADATA_KEY_COMPOSER = 4;
    public static final int METADATA_KEY_DATE = 5;
    public static final int METADATA_KEY_GENRE = 6;
    public static final int METADATA_KEY_TITLE = 7;
    public static final int METADATA_KEY_YEAR = 8;
    public static final int METADATA_KEY_DURATION = 9;
    public static final int METADATA_KEY_NUM_TRACKS = 10;
    public static final int METADATA_KEY_WRITER = 11;
    public static final int METADATA_KEY_MIMETYPE = 12;
    public static final int METADATA_KEY_ALBUMARTIST = 13;
    public static final int METADATA_KEY_DISC_NUMBER = 14;
    public static final int METADATA_KEY_COMPILATION = 15;
    public static final int METADATA_KEY_HAS_AUDIO = 16;
    public static final int METADATA_KEY_HAS_VIDEO = 17;
    public static final int METADATA_KEY_VIDEO_WIDTH = 18;
    public static final int METADATA_KEY_VIDEO_HEIGHT = 19;
    public static final int METADATA_KEY_BITRATE = 20;
    public static final int METADATA_KEY_VIDEO_ROTATION = 24;

    public MediaMetadataRetriever() {}

    public void setDataSource(String path) {}
    public void setDataSource(String uri, Map<String, String> headers) {}
    public void setDataSource(FileDescriptor fd) {}
    public void setDataSource(FileDescriptor fd, long offset, long length) {}
    public void setDataSource(Context context, Uri uri) {}
    public void setDataSource(MediaDataSource dataSource) {}

    public String extractMetadata(int keyCode) { return null; }
    public byte[] getEmbeddedPicture() { return null; }
    public Bitmap getFrameAtTime() { return null; }
    public Bitmap getFrameAtTime(long timeUs) { return null; }
    public Bitmap getFrameAtTime(long timeUs, int option) { return null; }

    public void release() {}

    @Override
    public void close() { release(); }
}
