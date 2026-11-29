package android.media;

import android.os.Bundle;
import android.os.Handler;
import android.view.Surface;
import java.io.IOException;
import java.nio.ByteBuffer;
import java.util.List;

public final class MediaCodec {
    public static final int BUFFER_FLAG_KEY_FRAME = 1;
    public static final int BUFFER_FLAG_SYNC_FRAME = 1;
    public static final int BUFFER_FLAG_CODEC_CONFIG = 2;
    public static final int BUFFER_FLAG_END_OF_STREAM = 4;
    public static final int BUFFER_FLAG_PARTIAL_FRAME = 8;

    public static final int CONFIGURE_FLAG_ENCODE = 1;

    public static final int CRYPTO_MODE_UNENCRYPTED = 0;
    public static final int CRYPTO_MODE_AES_CTR = 1;
    public static final int CRYPTO_MODE_AES_CBC = 2;

    public static final int INFO_TRY_AGAIN_LATER = -1;
    public static final int INFO_OUTPUT_FORMAT_CHANGED = -2;
    public static final int INFO_OUTPUT_BUFFERS_CHANGED = -3;

    public static final int VIDEO_SCALING_MODE_SCALE_TO_FIT = 1;
    public static final int VIDEO_SCALING_MODE_SCALE_TO_FIT_WITH_CROPPING = 2;

    public static final String PARAMETER_KEY_VIDEO_BITRATE = "video-bitrate";
    public static final String PARAMETER_KEY_SUSPEND = "drop-input-frames";
    public static final String PARAMETER_KEY_REQUEST_SYNC_FRAME = "request-sync";

    private final String mName;
    private MediaFormat mFormat = new MediaFormat();
    private Callback mCallback;
    private Handler mCallbackHandler;
    private OnFrameRenderedListener mFrameRenderedListener;

    private MediaCodec(String name) {
        mName = name;
    }

    public static MediaCodec createDecoderByType(String type) throws IOException {
        if (type == null) throw new NullPointerException("type");
        return new MediaCodec("decoder:" + type);
    }

    public static MediaCodec createEncoderByType(String type) throws IOException {
        if (type == null) throw new NullPointerException("type");
        return new MediaCodec("encoder:" + type);
    }

    public static MediaCodec createByCodecName(String name) throws IOException {
        if (name == null) throw new NullPointerException("name");
        return new MediaCodec(name);
    }

    public String getName() { return mName; }
    public String getCanonicalName() { return mName; }

    public void configure(MediaFormat format, Surface surface, MediaCrypto crypto, int flags) {
        if (format != null) mFormat = format;
    }

    public void start() {}
    public void stop() {}
    public void flush() {}
    public void reset() {}
    public void release() {}

    public int dequeueInputBuffer(long timeoutUs) { return INFO_TRY_AGAIN_LATER; }
    public ByteBuffer getInputBuffer(int index) { return null; }
    public ByteBuffer[] getInputBuffers() { return new ByteBuffer[0]; }

    public void queueInputBuffer(int index, int offset, int size, long presentationTimeUs, int flags) {}
    public void queueSecureInputBuffer(int index, int offset, CryptoInfo info, long presentationTimeUs, int flags) {}

    public int dequeueOutputBuffer(BufferInfo info, long timeoutUs) { return INFO_TRY_AGAIN_LATER; }
    public ByteBuffer getOutputBuffer(int index) { return null; }
    public ByteBuffer[] getOutputBuffers() { return new ByteBuffer[0]; }
    public MediaFormat getOutputFormat() { return mFormat; }
    public MediaFormat getOutputFormat(int index) { return mFormat; }
    public MediaFormat getInputFormat() { return mFormat; }

    public void releaseOutputBuffer(int index, boolean render) {}
    public void releaseOutputBuffer(int index, long renderTimestampNs) {}

    public void setCallback(Callback cb) { setCallback(cb, null); }
    public void setCallback(Callback cb, Handler handler) {
        mCallback = cb;
        mCallbackHandler = handler;
    }

    public void setOnFrameRenderedListener(OnFrameRenderedListener listener, Handler handler) {
        mFrameRenderedListener = listener;
    }

    public void setOutputSurface(Surface surface) {}
    public void detachOutputSurface() {}
    public void setParameters(Bundle params) {}
    public void setVideoScalingMode(int mode) {}
    public void subscribeToVendorParameters(List<String> names) {}
    public void unsubscribeFromVendorParameters(List<String> names) {}

    public interface OnFrameRenderedListener {
        void onFrameRendered(MediaCodec codec, long presentationTimeUs, long nanoTime);
    }

    public static final class BufferInfo {
        public int offset;
        public int size;
        public long presentationTimeUs;
        public int flags;

        public BufferInfo() {}

        public void set(int newOffset, int newSize, long newTimeUs, int newFlags) {
            offset = newOffset;
            size = newSize;
            presentationTimeUs = newTimeUs;
            flags = newFlags;
        }
    }

    public static final class CryptoInfo {
        public int numSubSamples;
        public int[] numBytesOfClearData;
        public int[] numBytesOfEncryptedData;
        public byte[] key;
        public byte[] iv;
        public int mode;
        private Pattern mPattern = new Pattern(0, 0);

        public CryptoInfo() {}

        public void set(int newNumSubSamples, int[] newNumBytesOfClearData,
                int[] newNumBytesOfEncryptedData, byte[] newKey, byte[] newIV, int newMode) {
            numSubSamples = newNumSubSamples;
            numBytesOfClearData = newNumBytesOfClearData;
            numBytesOfEncryptedData = newNumBytesOfEncryptedData;
            key = newKey;
            iv = newIV;
            mode = newMode;
        }

        public void setPattern(Pattern newPattern) {
            if (newPattern == null) throw new NullPointerException("newPattern");
            mPattern = newPattern;
        }

        public Pattern getPattern() {
            return mPattern;
        }

        public static final class Pattern {
            private int mEncryptBlocks;
            private int mSkipBlocks;

            public Pattern(int blocksToEncrypt, int blocksToSkip) {
                set(blocksToEncrypt, blocksToSkip);
            }

            public void set(int blocksToEncrypt, int blocksToSkip) {
                mEncryptBlocks = blocksToEncrypt;
                mSkipBlocks = blocksToSkip;
            }

            public int getSkipBlocks() { return mSkipBlocks; }
            public int getEncryptBlocks() { return mEncryptBlocks; }
        }
    }

    public static abstract class Callback {
        public Callback() {}
        public abstract void onInputBufferAvailable(MediaCodec codec, int index);
        public abstract void onOutputBufferAvailable(MediaCodec codec, int index, BufferInfo info);
        public abstract void onError(MediaCodec codec, CodecException e);
        public abstract void onOutputFormatChanged(MediaCodec codec, MediaFormat format);
    }

    public static final class CodecException extends IllegalStateException {
        public static final int ERROR_INSUFFICIENT_RESOURCE = 1100;
        public static final int ERROR_RECLAIMED = 1101;

        private final int mErrorCode;
        private final boolean mRecoverable;
        private final boolean mTransient;
        private final String mDiagnosticInfo;

        public CodecException(int errorCode, String detailMessage) {
            this(errorCode, false, false, detailMessage);
        }

        CodecException(int errorCode, boolean recoverable, boolean isTransient, String detailMessage) {
            super(detailMessage);
            mErrorCode = errorCode;
            mRecoverable = recoverable;
            mTransient = isTransient;
            mDiagnosticInfo = "android.media.MediaCodec.error_" + errorCode;
        }

        public boolean isTransient() { return mTransient; }
        public boolean isRecoverable() { return mRecoverable; }
        public int getErrorCode() { return mErrorCode; }
        public String getDiagnosticInfo() { return mDiagnosticInfo; }
    }

    public static final class CryptoException extends RuntimeException {
        public static final int ERROR_NO_KEY = 1;
        public static final int ERROR_KEY_EXPIRED = 2;
        public static final int ERROR_RESOURCE_BUSY = 3;
        public static final int ERROR_INSUFFICIENT_OUTPUT_PROTECTION = 4;
        public static final int ERROR_SESSION_NOT_OPENED = 5;
        public static final int ERROR_UNSUPPORTED_OPERATION = 6;

        private final int mErrorCode;

        public CryptoException(int errorCode, String detailMessage) {
            super(detailMessage);
            mErrorCode = errorCode;
        }

        public int getErrorCode() { return mErrorCode; }
    }
}
