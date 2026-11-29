package java.security;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.security.cert.Certificate;
import java.security.cert.CertificateException;
import java.util.Collections;
import java.util.Enumeration;
import java.util.LinkedHashMap;
import java.util.Map;
import javax.crypto.spec.SecretKeySpec;

/** Holds trusted certificate entries and process/app-local AndroidKeyStore secret keys. */
public class KeyStore {
    public interface LoadStoreParameter {
        ProtectionParameter getProtectionParameter();
    }

    public interface ProtectionParameter {}

    private static final Map<String, Key> sAndroidKeyStoreKeys = new LinkedHashMap<String, Key>();

    private final String type;
    private final boolean androidKeyStore;
    private final Map<String, Certificate> certificates = new LinkedHashMap<String, Certificate>();
    private final Map<String, Key> localKeys = new LinkedHashMap<String, Key>();

    protected KeyStore(String type) {
        this.type = type;
        this.androidKeyStore = "AndroidKeyStore".equalsIgnoreCase(type);
    }

    public static KeyStore getInstance(String type) throws KeyStoreException {
        if (type == null) throw new NullPointerException("type");
        return new KeyStore(type);
    }

    public static KeyStore getInstance(String type, String provider)
            throws KeyStoreException, NoSuchProviderException {
        return getInstance(type);
    }

    public static String getDefaultType() { return "PKCS12"; }
    public String getType() { return type; }

    public void load(InputStream stream, char[] password)
            throws IOException, NoSuchAlgorithmException, CertificateException {}

    public void load(LoadStoreParameter param)
            throws IOException, NoSuchAlgorithmException, CertificateException {}

    public void store(OutputStream stream, char[] password)
            throws IOException, NoSuchAlgorithmException, CertificateException {}

    public void store(LoadStoreParameter param)
            throws IOException, NoSuchAlgorithmException, CertificateException {}

    private static File keyFileForAlias(String alias) {
        try {
            android.app.Application app = android.app.ActivityThread.currentApplication();
            if (app == null) return null;
            File filesDir = app.getFilesDir();
            if (filesDir == null) return null;
            File dir = new File(filesDir, ".kudroid_keystore");
            if (!dir.exists()) dir.mkdirs();
            String safe = Integer.toHexString(alias.hashCode()) + "_" + alias.replaceAll("[^A-Za-z0-9._-]", "_");
            return new File(dir, safe + ".key");
        } catch (Throwable ignored) {
            return null;
        }
    }

    private static Key loadPersistedKey(String alias) {
        File f = keyFileForAlias(alias);
        if (f == null || !f.isFile()) return null;
        try {
            FileInputStream in = new FileInputStream(f);
            try {
                int algLen = in.read();
                if (algLen <= 0 || algLen > 64) return null;
                byte[] algBytes = new byte[algLen];
                if (in.read(algBytes) != algLen) return null;
                int keyLen = in.read();
                if (keyLen <= 0 || keyLen > 64) return null;
                byte[] keyBytes = new byte[keyLen];
                if (in.read(keyBytes) != keyLen) return null;
                return new SecretKeySpec(keyBytes, new String(algBytes, "UTF-8"));
            } finally {
                in.close();
            }
        } catch (Throwable ignored) {
            return null;
        }
    }

    private static void savePersistedKey(String alias, Key key) {
        if (key == null) return;
        byte[] encoded = key.getEncoded();
        String alg = key.getAlgorithm();
        if (encoded == null || alg == null || encoded.length > 64 || alg.length() > 64) return;
        File f = keyFileForAlias(alias);
        if (f == null) return;
        try {
            byte[] algBytes = alg.getBytes("UTF-8");
            FileOutputStream out = new FileOutputStream(f);
            try {
                out.write(algBytes.length);
                out.write(algBytes);
                out.write(encoded.length);
                out.write(encoded);
            } finally {
                out.close();
            }
        } catch (Throwable ignored) {
        }
    }

    private Map<String, Key> keyMap() {
        return androidKeyStore ? sAndroidKeyStoreKeys : localKeys;
    }

    public Key getKey(String alias, char[] password)
            throws KeyStoreException, NoSuchAlgorithmException, UnrecoverableKeyException {
        if (alias == null) return null;
        Map<String, Key> map = keyMap();
        synchronized (map) {
            Key k = map.get(alias);
            if (k == null && androidKeyStore) {
                k = loadPersistedKey(alias);
                if (k != null) map.put(alias, k);
            }
            return k;
        }
    }

    public Certificate[] getCertificateChain(String alias) throws KeyStoreException { return null; }

    public Certificate getCertificate(String alias) throws KeyStoreException {
        synchronized (certificates) {
            return certificates.get(alias);
        }
    }

    public void setKeyEntry(String alias, Key key, char[] password, Certificate[] chain)
            throws KeyStoreException {
        if (alias == null) throw new NullPointerException("alias == null");
        Map<String, Key> map = keyMap();
        synchronized (map) {
            if (key == null) {
                map.remove(alias);
            } else {
                map.put(alias, key);
                if (androidKeyStore) savePersistedKey(alias, key);
            }
        }
        if (chain != null && chain.length > 0) setCertificateEntry(alias, chain[0]);
    }

    public void setCertificateEntry(String alias, Certificate cert) throws KeyStoreException {
        if (alias == null) throw new NullPointerException("alias == null");
        synchronized (certificates) {
            if (cert == null) certificates.remove(alias); else certificates.put(alias, cert);
        }
    }

    public void deleteEntry(String alias) throws KeyStoreException {
        if (alias == null) return;
        Map<String, Key> map = keyMap();
        synchronized (map) {
            map.remove(alias);
            if (androidKeyStore) {
                File f = keyFileForAlias(alias);
                if (f != null && f.exists()) f.delete();
            }
        }
        synchronized (certificates) {
            certificates.remove(alias);
        }
    }

    public Enumeration<String> aliases() throws KeyStoreException {
        java.util.LinkedHashSet<String> all = new java.util.LinkedHashSet<String>();
        Map<String, Key> map = keyMap();
        synchronized (map) {
            all.addAll(map.keySet());
        }
        synchronized (certificates) {
            all.addAll(certificates.keySet());
        }
        return Collections.enumeration(new java.util.ArrayList<String>(all));
    }

    public boolean containsAlias(String alias) throws KeyStoreException {
        if (alias == null) return false;
        Map<String, Key> map = keyMap();
        synchronized (map) {
            if (map.containsKey(alias)) return true;
            if (androidKeyStore) {
                Key k = loadPersistedKey(alias);
                if (k != null) {
                    map.put(alias, k);
                    return true;
                }
            }
        }
        synchronized (certificates) {
            return certificates.containsKey(alias);
        }
    }

    public int size() throws KeyStoreException {
        int count = 0;
        Enumeration<String> e = aliases();
        while (e.hasMoreElements()) {
            e.nextElement();
            count++;
        }
        return count;
    }

    public boolean isKeyEntry(String alias) throws KeyStoreException {
        if (alias == null) return false;
        Map<String, Key> map = keyMap();
        synchronized (map) {
            if (map.containsKey(alias)) return true;
            if (androidKeyStore) {
                Key k = loadPersistedKey(alias);
                if (k != null) {
                    map.put(alias, k);
                    return true;
                }
            }
        }
        return false;
    }

    public boolean isCertificateEntry(String alias) throws KeyStoreException {
        synchronized (certificates) {
            return certificates.containsKey(alias);
        }
    }
}
