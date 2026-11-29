package javax.crypto.spec;

import java.security.spec.AlgorithmParameterSpec;
import java.util.Arrays;

public class GCMParameterSpec implements AlgorithmParameterSpec {
    private final byte[] iv;
    private final int tLen;

    public GCMParameterSpec(int tLen, byte[] src) {
        if (src == null) throw new IllegalArgumentException("src array is null");
        if (tLen < 0) throw new IllegalArgumentException("Length argument is negative");
        this.tLen = tLen;
        this.iv = Arrays.copyOf(src, src.length);
    }

    public GCMParameterSpec(int tLen, byte[] src, int offset, int len) {
        if (src == null) throw new IllegalArgumentException("src array is null");
        if (tLen < 0) throw new IllegalArgumentException("Length argument is negative");
        if (offset < 0 || len < 0 || offset > src.length - len) {
            throw new IllegalArgumentException("Invalid offset/len");
        }
        this.tLen = tLen;
        this.iv = Arrays.copyOfRange(src, offset, offset + len);
    }

    public int getTLen() { return tLen; }
    public byte[] getIV() { return Arrays.copyOf(iv, iv.length); }
}
