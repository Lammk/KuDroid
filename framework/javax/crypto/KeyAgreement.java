package javax.crypto;

import java.security.InvalidKeyException;
import java.security.Key;
import java.security.NoSuchAlgorithmException;
import java.security.SecureRandom;
import java.security.interfaces.ECPrivateKey;
import java.security.interfaces.ECPublicKey;
import libcore.io.KuCrypto;

public class KeyAgreement {
    private final String algorithm;
    private ECPrivateKey privateKey;
    private byte[] secret;

    private KeyAgreement(String algorithm) { this.algorithm = algorithm; }

    public static final KeyAgreement getInstance(String algorithm) throws NoSuchAlgorithmException {
        if (algorithm == null) throw new NullPointerException("algorithm");
        if (!"ECDH".equalsIgnoreCase(algorithm) || !KuCrypto.ecAvailable()) {
            throw new NoSuchAlgorithmException(algorithm);
        }
        return new KeyAgreement(algorithm);
    }

    public final String getAlgorithm() { return algorithm; }

    public final void init(Key key) throws InvalidKeyException { init(key, null); }

    public final void init(Key key, SecureRandom random) throws InvalidKeyException {
        if (!(key instanceof ECPrivateKey) || key.getEncoded() == null) {
            throw new InvalidKeyException("An encoded EC private key is required");
        }
        if (secret != null) java.util.Arrays.fill(secret, (byte) 0);
        secret = null;
        privateKey = (ECPrivateKey) key;
    }

    public final Key doPhase(Key key, boolean lastPhase) throws InvalidKeyException {
        if (privateKey == null || secret != null || !lastPhase) {
            throw new IllegalStateException("ECDH requires one final phase after initialization");
        }
        if (!(key instanceof ECPublicKey)) throw new InvalidKeyException("An EC public key is required");
        secret = KuCrypto.deriveEcSecret(privateKey.getEncoded(), key.getEncoded());
        if (secret == null) throw new InvalidKeyException("The peer key is invalid or uses a different curve");
        return null;
    }

    public final byte[] generateSecret() {
        if (secret == null) throw new IllegalStateException("No completed key agreement");
        byte[] result = secret;
        secret = null;
        return result;
    }
}
