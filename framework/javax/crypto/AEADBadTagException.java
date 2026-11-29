package javax.crypto;

public class AEADBadTagException extends BadPaddingException {
    public AEADBadTagException() { super(); }
    public AEADBadTagException(String msg) { super(msg); }
}
