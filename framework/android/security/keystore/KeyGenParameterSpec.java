package android.security.keystore;

import java.security.spec.AlgorithmParameterSpec;
import java.util.Date;

public final class KeyGenParameterSpec implements AlgorithmParameterSpec {
    private final String mKeystoreAlias;
    private final int mPurposes;
    private final int mKeySize;
    private final String[] mBlockModes;
    private final String[] mEncryptionPaddings;
    private final String[] mSignaturePaddings;
    private final String[] mDigests;
    private final boolean mRandomizedEncryptionRequired;
    private final boolean mUserAuthenticationRequired;
    private final int mUserAuthenticationValidityDurationSeconds;

    private KeyGenParameterSpec(Builder b) {
        mKeystoreAlias = b.mKeystoreAlias;
        mPurposes = b.mPurposes;
        mKeySize = b.mKeySize;
        mBlockModes = b.mBlockModes != null ? b.mBlockModes.clone() : new String[0];
        mEncryptionPaddings = b.mEncryptionPaddings != null ? b.mEncryptionPaddings.clone() : new String[0];
        mSignaturePaddings = b.mSignaturePaddings != null ? b.mSignaturePaddings.clone() : new String[0];
        mDigests = b.mDigests != null ? b.mDigests.clone() : new String[0];
        mRandomizedEncryptionRequired = b.mRandomizedEncryptionRequired;
        mUserAuthenticationRequired = b.mUserAuthenticationRequired;
        mUserAuthenticationValidityDurationSeconds = b.mUserAuthenticationValidityDurationSeconds;
    }

    public String getKeystoreAlias() { return mKeystoreAlias; }
    public int getPurposes() { return mPurposes; }
    public int getKeySize() { return mKeySize; }
    public String[] getBlockModes() { return mBlockModes.clone(); }
    public String[] getEncryptionPaddings() { return mEncryptionPaddings.clone(); }
    public String[] getSignaturePaddings() { return mSignaturePaddings.clone(); }
    public String[] getDigests() { return mDigests.clone(); }
    public boolean isRandomizedEncryptionRequired() { return mRandomizedEncryptionRequired; }
    public boolean isUserAuthenticationRequired() { return mUserAuthenticationRequired; }
    public int getUserAuthenticationValidityDurationSeconds() { return mUserAuthenticationValidityDurationSeconds; }

    public static final class Builder {
        private final String mKeystoreAlias;
        private final int mPurposes;
        private int mKeySize = -1;
        private String[] mBlockModes;
        private String[] mEncryptionPaddings;
        private String[] mSignaturePaddings;
        private String[] mDigests;
        private boolean mRandomizedEncryptionRequired = true;
        private boolean mUserAuthenticationRequired = false;
        private int mUserAuthenticationValidityDurationSeconds = -1;

        public Builder(String keystoreAlias, int purposes) {
            if (keystoreAlias == null || keystoreAlias.length() == 0) {
                throw new NullPointerException("keystoreAlias == null or empty");
            }
            mKeystoreAlias = keystoreAlias;
            mPurposes = purposes;
        }

        public Builder setKeySize(int keySize) {
            if (keySize < 0) throw new IllegalArgumentException("keySize < 0");
            mKeySize = keySize;
            return this;
        }

        public Builder setBlockModes(String... blockModes) {
            mBlockModes = blockModes != null ? blockModes.clone() : new String[0];
            return this;
        }

        public Builder setEncryptionPaddings(String... paddings) {
            mEncryptionPaddings = paddings != null ? paddings.clone() : new String[0];
            return this;
        }

        public Builder setSignaturePaddings(String... paddings) {
            mSignaturePaddings = paddings != null ? paddings.clone() : new String[0];
            return this;
        }

        public Builder setDigests(String... digests) {
            mDigests = digests != null ? digests.clone() : new String[0];
            return this;
        }

        public Builder setRandomizedEncryptionRequired(boolean required) {
            mRandomizedEncryptionRequired = required;
            return this;
        }

        public Builder setUserAuthenticationRequired(boolean required) {
            mUserAuthenticationRequired = required;
            return this;
        }

        public Builder setUserAuthenticationValidityDurationSeconds(int seconds) {
            mUserAuthenticationValidityDurationSeconds = seconds;
            return this;
        }

        public Builder setKeyValidityStart(Date startDate) { return this; }
        public Builder setKeyValidityEnd(Date endDate) { return this; }
        public Builder setInvalidatedByBiometricEnrollment(boolean invalidateKey) { return this; }
        public Builder setUnlockedDeviceRequired(boolean unlockedDeviceRequired) { return this; }
        public Builder setIsStrongBoxBacked(boolean isStrongBoxBacked) { return this; }

        public KeyGenParameterSpec build() {
            return new KeyGenParameterSpec(this);
        }
    }
}
