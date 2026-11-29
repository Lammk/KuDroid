package javax.crypto;

import android.security.keystore.KeyGenParameterSpec;
import java.security.InvalidAlgorithmParameterException;
import java.security.KeyStore;
import java.security.NoSuchAlgorithmException;
import java.security.NoSuchProviderException;
import java.security.Provider;
import java.security.SecureRandom;
import java.security.spec.AlgorithmParameterSpec;
import javax.crypto.spec.SecretKeySpec;

public class KeyGenerator {
    private final String algorithm;
    private final String providerName;
    private int keySizeBits = 256;
    private String keystoreAlias;
    private SecureRandom random;

    private KeyGenerator(String algorithm, String providerName) {
        this.algorithm = algorithm;
        this.providerName = providerName;
        if ("AES".equalsIgnoreCase(algorithm)) {
            this.keySizeBits = 128;
        } else if ("HmacSHA256".equalsIgnoreCase(algorithm)) {
            this.keySizeBits = 256;
        }
    }

    public static KeyGenerator getInstance(String algorithm) throws NoSuchAlgorithmException {
        if (algorithm == null) throw new NullPointerException("algorithm");
        return new KeyGenerator(algorithm, null);
    }

    public static KeyGenerator getInstance(String algorithm, String provider)
            throws NoSuchAlgorithmException, NoSuchProviderException {
        if (algorithm == null) throw new NullPointerException("algorithm");
        if (provider == null || provider.length() == 0) throw new IllegalArgumentException("provider");
        return new KeyGenerator(algorithm, provider);
    }

    public static KeyGenerator getInstance(String algorithm, Provider provider)
            throws NoSuchAlgorithmException {
        if (algorithm == null) throw new NullPointerException("algorithm");
        if (provider == null) throw new IllegalArgumentException("provider");
        return new KeyGenerator(algorithm, provider.getName());
    }

    public final String getAlgorithm() { return algorithm; }

    public final void init(SecureRandom random) {
        this.random = random;
    }

    public final void init(int keysize) {
        init(keysize, null);
    }

    public final void init(int keysize, SecureRandom random) {
        if (keysize <= 0 || (keysize % 8) != 0) {
            throw new IllegalArgumentException("Invalid keysize: " + keysize);
        }
        this.keySizeBits = keysize;
        this.random = random;
    }

    public final void init(AlgorithmParameterSpec params) throws InvalidAlgorithmParameterException {
        init(params, null);
    }

    public final void init(AlgorithmParameterSpec params, SecureRandom random)
            throws InvalidAlgorithmParameterException {
        this.random = random;
        if (params instanceof KeyGenParameterSpec) {
            KeyGenParameterSpec spec = (KeyGenParameterSpec) params;
            this.keystoreAlias = spec.getKeystoreAlias();
            int size = spec.getKeySize();
            if (size > 0) this.keySizeBits = size;
        }
    }

    public final SecretKey generateKey() {
        SecureRandom rng = random != null ? random : new SecureRandom();
        int byteLen = keySizeBits > 0 ? (keySizeBits / 8) : 32;
        byte[] raw = new byte[byteLen];
        rng.nextBytes(raw);
        SecretKeySpec key = new SecretKeySpec(raw, algorithm);
        if ("AndroidKeyStore".equalsIgnoreCase(providerName) && keystoreAlias != null) {
            try {
                KeyStore ks = KeyStore.getInstance("AndroidKeyStore");
                ks.load(null);
                ks.setKeyEntry(keystoreAlias, key, null, null);
            } catch (Exception ignored) {
            }
        }
        return key;
    }
}
