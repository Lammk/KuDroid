package javax.crypto;

import java.io.ByteArrayOutputStream;
import java.security.InvalidAlgorithmParameterException;
import java.security.InvalidKeyException;
import java.security.Key;
import java.security.NoSuchAlgorithmException;
import java.security.NoSuchProviderException;
import java.security.Provider;
import java.security.spec.AlgorithmParameterSpec;
import java.util.Arrays;
import javax.crypto.spec.GCMParameterSpec;
import javax.crypto.spec.IvParameterSpec;
import libcore.io.KuCrypto;

public class Cipher {
    public static final int ENCRYPT_MODE = 1;
    public static final int DECRYPT_MODE = 2;
    public static final int WRAP_MODE = 3;
    public static final int UNWRAP_MODE = 4;
    public static final int PUBLIC_KEY = 1;
    public static final int PRIVATE_KEY = 2;
    public static final int SECRET_KEY = 3;

    private static final byte[] ZERO_BLOCK = new byte[16];

    private final String algorithm;
    private final boolean gcm;
    private byte[] key;
    private byte[] iv;
    private int gcmTagBits = 128;
    private boolean encrypt;
    private final ByteArrayOutputStream aadBuf = new ByteArrayOutputStream();
    private final ByteArrayOutputStream inputBuf = new ByteArrayOutputStream();

    private Cipher(String algorithm, boolean gcm) {
        this.algorithm = algorithm;
        this.gcm = gcm;
    }

    public static Cipher getInstance(String transformation)
            throws NoSuchAlgorithmException, NoSuchPaddingException {
        if (transformation == null) throw new NoSuchAlgorithmException("Null transformation");
        String[] parts = transformation.split("/", -1);
        if (parts.length != 3 || !"AES".equalsIgnoreCase(parts[0].trim()) || !KuCrypto.symmetricAvailable()) {
            throw new NoSuchAlgorithmException(transformation);
        }
        String mode = parts[1].trim();
        String padding = parts[2].trim();
        if ("CBC".equalsIgnoreCase(mode)) {
            if (!"PKCS5Padding".equalsIgnoreCase(padding) && !"PKCS7Padding".equalsIgnoreCase(padding)) {
                throw new NoSuchPaddingException(padding);
            }
            return new Cipher(transformation, false);
        }
        if ("GCM".equalsIgnoreCase(mode)) {
            if (!"NoPadding".equalsIgnoreCase(padding)) {
                throw new NoSuchPaddingException(padding);
            }
            return new Cipher(transformation, true);
        }
        throw new NoSuchAlgorithmException(transformation);
    }

    public static Cipher getInstance(String transformation, String provider)
            throws NoSuchAlgorithmException, NoSuchProviderException, NoSuchPaddingException {
        return getInstance(transformation);
    }

    public static Cipher getInstance(String transformation, Provider provider)
            throws NoSuchAlgorithmException, NoSuchPaddingException {
        return getInstance(transformation);
    }

    public final String getAlgorithm() { return algorithm; }
    public final int getBlockSize() { return 16; }
    public final byte[] getIV() { return iv == null ? null : Arrays.copyOf(iv, iv.length); }

    public final int getOutputSize(int inputLength) {
        if (key == null) throw new IllegalStateException("Cipher not initialized");
        if (inputLength < 0) throw new IllegalArgumentException("Negative input length");
        int totalIn = inputBuf.size() + inputLength;
        if (gcm) {
            int tagBytes = gcmTagBits / 8;
            return encrypt ? (totalIn + tagBytes) : Math.max(0, totalIn - tagBytes);
        }
        long size = encrypt ? ((long) totalIn / 16 + 1) * 16 : ((long) totalIn + 15) / 16 * 16;
        if (size > Integer.MAX_VALUE) throw new IllegalArgumentException("Input too large");
        return (int) size;
    }

    public final void init(int opmode, Key key) throws InvalidKeyException {
        try { init(opmode, key, (AlgorithmParameterSpec) null); }
        catch (InvalidAlgorithmParameterException error) { throw new InvalidKeyException(error.getMessage()); }
    }

    public final void init(int opmode, Key newKey, AlgorithmParameterSpec parameters)
            throws InvalidKeyException, InvalidAlgorithmParameterException {
        if (key != null) Arrays.fill(key, (byte) 0);
        key = iv = null;
        aadBuf.reset();
        inputBuf.reset();
        if (opmode < ENCRYPT_MODE || opmode > UNWRAP_MODE) throw new IllegalArgumentException("Invalid opmode");
        if (opmode != ENCRYPT_MODE && opmode != DECRYPT_MODE) {
            throw new InvalidKeyException("Key wrapping is unavailable");
        }
        if (!(newKey instanceof SecretKey) || !"AES".equalsIgnoreCase(newKey.getAlgorithm()) ||
                !"RAW".equalsIgnoreCase(newKey.getFormat())) {
            throw new InvalidKeyException("Expected raw AES key");
        }
        byte[] encoded = newKey.getEncoded();
        if (encoded == null || (encoded.length != 16 && encoded.length != 24 && encoded.length != 32)) {
            throw new InvalidKeyException("AES key must contain 16, 24 or 32 bytes");
        }
        byte[] nextIV;
        if (gcm) {
            if (parameters == null) {
                if (opmode == DECRYPT_MODE) throw new InvalidAlgorithmParameterException("IV required for decryption");
                nextIV = KuCrypto.randomBytes(12);
                gcmTagBits = 128;
            } else if (parameters instanceof GCMParameterSpec) {
                GCMParameterSpec spec = (GCMParameterSpec) parameters;
                int tLen = spec.getTLen();
                if (tLen != 96 && tLen != 104 && tLen != 112 && tLen != 120 && tLen != 128) {
                    throw new InvalidAlgorithmParameterException("Unsupported GCM tag length: " + tLen);
                }
                nextIV = spec.getIV();
                if (nextIV.length == 0) throw new InvalidAlgorithmParameterException("Empty GCM IV");
                gcmTagBits = tLen;
            } else if (parameters instanceof IvParameterSpec) {
                nextIV = ((IvParameterSpec) parameters).getIV();
                if (nextIV.length == 0) throw new InvalidAlgorithmParameterException("Empty GCM IV");
                gcmTagBits = 128;
            } else {
                throw new InvalidAlgorithmParameterException("Expected GCMParameterSpec");
            }
        } else {
            if (parameters == null) {
                if (opmode == DECRYPT_MODE) throw new InvalidAlgorithmParameterException("IV required for decryption");
                nextIV = KuCrypto.randomBytes(16);
            } else {
                if (!(parameters instanceof IvParameterSpec)) {
                    throw new InvalidAlgorithmParameterException("Expected IvParameterSpec");
                }
                nextIV = ((IvParameterSpec) parameters).getIV();
                if (nextIV.length != 16) throw new InvalidAlgorithmParameterException("AES IV must contain 16 bytes");
            }
        }
        key = Arrays.copyOf(encoded, encoded.length);
        iv = nextIV;
        encrypt = opmode == ENCRYPT_MODE;
    }

    public final void updateAAD(byte[] src) {
        if (src == null) throw new IllegalArgumentException("src == null");
        updateAAD(src, 0, src.length);
    }

    public final void updateAAD(byte[] src, int offset, int len) {
        if (key == null) throw new IllegalStateException("Cipher not initialized");
        if (src == null || offset < 0 || len < 0 || offset > src.length - len) {
            throw new IllegalArgumentException("Invalid AAD range");
        }
        if (len > 0) aadBuf.write(src, offset, len);
    }

    public final byte[] update(byte[] input) {
        if (input == null) throw new IllegalArgumentException("input == null");
        return update(input, 0, input.length);
    }

    public final byte[] update(byte[] input, int offset, int length) {
        if (key == null) throw new IllegalStateException("Cipher not initialized");
        if (input == null || offset < 0 || length < 0 || offset > input.length - length) {
            throw new IllegalArgumentException("Invalid input range");
        }
        if (length > 0) inputBuf.write(input, offset, length);
        return new byte[0];
    }

    public final byte[] doFinal() throws IllegalBlockSizeException, BadPaddingException {
        return doFinal(new byte[0], 0, 0);
    }

    public final byte[] doFinal(byte[] input) throws IllegalBlockSizeException, BadPaddingException {
        return doFinal(input, 0, input == null ? 0 : input.length);
    }

    public final byte[] doFinal(byte[] input, int offset, int length)
            throws IllegalBlockSizeException, BadPaddingException {
        if (key == null) throw new IllegalStateException("Cipher not initialized");
        if (input == null || offset < 0 || length < 0 || offset > input.length - length) {
            throw new IllegalArgumentException("Invalid input range");
        }
        if (length > 0) inputBuf.write(input, offset, length);
        byte[] bytes = inputBuf.toByteArray();
        byte[] aad = aadBuf.toByteArray();
        inputBuf.reset();
        aadBuf.reset();
        try {
            if (gcm) {
                return aesGcm(encrypt, key, iv, aad, bytes, gcmTagBits / 8);
            }
            return KuCrypto.aesCbc(encrypt, key, iv, bytes);
        } finally {
            Arrays.fill(bytes, (byte) 0);
        }
    }

    private static byte[] aesEncryptBlock(byte[] key, byte[] block16) {
        byte[] out = KuCrypto.aesCbc(true, key, ZERO_BLOCK, block16);
        return Arrays.copyOf(out, 16);
    }

    private static byte[] aesGcm(boolean encrypt, byte[] key, byte[] iv, byte[] aad,
            byte[] input, int tagBytes) throws BadPaddingException {
        byte[] h = aesEncryptBlock(key, ZERO_BLOCK);
        byte[] j0 = computeJ0(h, iv);
        byte[] ctr0 = inc32(j0);
        if (encrypt) {
            byte[] ct = gctr(key, ctr0, input, 0, input.length);
            byte[] s = ghash(h, aad, ct, 0, ct.length);
            byte[] fullTag = gctr(key, j0, s, 0, 16);
            byte[] out = new byte[ct.length + tagBytes];
            System.arraycopy(ct, 0, out, 0, ct.length);
            System.arraycopy(fullTag, 0, out, ct.length, tagBytes);
            return out;
        }
        if (input.length < tagBytes) {
            throw new AEADBadTagException("Ciphertext shorter than GCM tag");
        }
        int ctLen = input.length - tagBytes;
        byte[] s = ghash(h, aad, input, 0, ctLen);
        byte[] expectedTag = gctr(key, j0, s, 0, 16);
        int diff = 0;
        for (int i = 0; i < tagBytes; i++) {
            diff |= (expectedTag[i] ^ input[ctLen + i]) & 0xff;
        }
        if (diff != 0) {
            throw new AEADBadTagException("Tag mismatch");
        }
        return gctr(key, ctr0, input, 0, ctLen);
    }

    private static byte[] computeJ0(byte[] h, byte[] iv) {
        if (iv.length == 12) {
            byte[] j0 = new byte[16];
            System.arraycopy(iv, 0, j0, 0, 12);
            j0[15] = 1;
            return j0;
        }
        return ghash(h, new byte[0], iv, 0, iv.length);
    }

    private static byte[] inc32(byte[] block) {
        byte[] next = Arrays.copyOf(block, 16);
        int ctr = ((next[12] & 0xff) << 24) | ((next[13] & 0xff) << 16)
                | ((next[14] & 0xff) << 8) | (next[15] & 0xff);
        ctr++;
        next[12] = (byte) (ctr >>> 24);
        next[13] = (byte) (ctr >>> 16);
        next[14] = (byte) (ctr >>> 8);
        next[15] = (byte) ctr;
        return next;
    }

    private static byte[] gctr(byte[] key, byte[] icb, byte[] src, int off, int len) {
        byte[] out = new byte[len];
        byte[] cb = Arrays.copyOf(icb, 16);
        int pos = 0;
        while (pos < len) {
            byte[] ks = aesEncryptBlock(key, cb);
            int chunk = Math.min(16, len - pos);
            for (int i = 0; i < chunk; i++) {
                out[pos + i] = (byte) (src[off + pos + i] ^ ks[i]);
            }
            pos += chunk;
            if (pos < len) cb = inc32(cb);
        }
        return out;
    }

    private static byte[] ghash(byte[] h, byte[] aad, byte[] data, int dataOff, int dataLen) {
        long hHi = readLongBE(h, 0);
        long hLo = readLongBE(h, 8);
        long yHi = 0L;
        long yLo = 0L;
        long[] y = new long[] { 0L, 0L };
        ghashUpdate(y, hHi, hLo, aad, 0, aad.length);
        ghashUpdate(y, hHi, hLo, data, dataOff, dataLen);
        long aadBits = ((long) aad.length) * 8L;
        long dataBits = ((long) dataLen) * 8L;
        y[0] ^= aadBits;
        y[1] ^= dataBits;
        gfMul(y, hHi, hLo);
        byte[] out = new byte[16];
        writeLongBE(out, 0, y[0]);
        writeLongBE(out, 8, y[1]);
        return out;
    }

    private static void ghashUpdate(long[] y, long hHi, long hLo, byte[] src, int off, int len) {
        int pos = 0;
        byte[] pad = new byte[16];
        while (pos < len) {
            int chunk = Math.min(16, len - pos);
            long bHi, bLo;
            if (chunk == 16) {
                bHi = readLongBE(src, off + pos);
                bLo = readLongBE(src, off + pos + 8);
            } else {
                Arrays.fill(pad, (byte) 0);
                System.arraycopy(src, off + pos, pad, 0, chunk);
                bHi = readLongBE(pad, 0);
                bLo = readLongBE(pad, 8);
            }
            y[0] ^= bHi;
            y[1] ^= bLo;
            gfMul(y, hHi, hLo);
            pos += chunk;
        }
    }

    private static void gfMul(long[] y, long hHi, long hLo) {
        long xHi = y[0];
        long xLo = y[1];
        long zHi = 0L;
        long zLo = 0L;
        long vHi = hHi;
        long vLo = hLo;
        for (int i = 0; i < 64; i++) {
            if (((xHi >>> (63 - i)) & 1L) != 0L) {
                zHi ^= vHi;
                zLo ^= vLo;
            }
            boolean lsb = (vLo & 1L) != 0L;
            vLo = (vLo >>> 1) | (vHi << 63);
            vHi >>>= 1;
            if (lsb) vHi ^= 0xE100000000000000L;
        }
        for (int i = 0; i < 64; i++) {
            if (((xLo >>> (63 - i)) & 1L) != 0L) {
                zHi ^= vHi;
                zLo ^= vLo;
            }
            boolean lsb = (vLo & 1L) != 0L;
            vLo = (vLo >>> 1) | (vHi << 63);
            vHi >>>= 1;
            if (lsb) vHi ^= 0xE100000000000000L;
        }
        y[0] = zHi;
        y[1] = zLo;
    }

    private static long readLongBE(byte[] b, int off) {
        return ((b[off] & 0xffL) << 56) | ((b[off + 1] & 0xffL) << 48)
                | ((b[off + 2] & 0xffL) << 40) | ((b[off + 3] & 0xffL) << 32)
                | ((b[off + 4] & 0xffL) << 24) | ((b[off + 5] & 0xffL) << 16)
                | ((b[off + 6] & 0xffL) << 8) | (b[off + 7] & 0xffL);
    }

    private static void writeLongBE(byte[] b, int off, long v) {
        b[off] = (byte) (v >>> 56);
        b[off + 1] = (byte) (v >>> 48);
        b[off + 2] = (byte) (v >>> 40);
        b[off + 3] = (byte) (v >>> 32);
        b[off + 4] = (byte) (v >>> 24);
        b[off + 5] = (byte) (v >>> 16);
        b[off + 6] = (byte) (v >>> 8);
        b[off + 7] = (byte) v;
    }
}
