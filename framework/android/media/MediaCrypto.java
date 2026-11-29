package android.media;

import java.util.UUID;

public final class MediaCrypto {
    public MediaCrypto(UUID uuid, byte[] initData) throws MediaCryptoException {
        if (uuid == null) throw new IllegalArgumentException("uuid == null");
        throw new MediaCryptoException("DRM scheme not supported: " + uuid);
    }

    public static boolean isCryptoSchemeSupported(UUID uuid) {
        return false;
    }

    public boolean requiresSecureDecoderComponent(String mime) {
        return false;
    }

    public void setMediaDrmSession(byte[] sessionId) throws MediaCryptoException {
        throw new MediaCryptoException("MediaCrypto not initialized");
    }

    public void release() {}
}
