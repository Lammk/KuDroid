package java.security.spec;

public class ECPublicKeySpec implements KeySpec {
    private final ECPoint point;
    private final ECParameterSpec parameters;

    public ECPublicKeySpec(ECPoint w, ECParameterSpec params) {
        if (w == null || params == null) throw new NullPointerException();
        if (ECPoint.POINT_INFINITY.equals(w)) throw new IllegalArgumentException("Point at infinity");
        point = w;
        parameters = params;
    }

    public ECPoint getW() { return point; }

    public ECParameterSpec getParams() { return parameters; }
}
