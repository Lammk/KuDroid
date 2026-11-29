package android.util;

import java.io.Closeable;
import java.io.EOFException;
import java.io.IOException;
import java.io.Reader;

/** Read JSON tokens incrementally without buffering the whole document. */
public final class JsonReader implements Closeable {
    private static final int EMPTY_DOCUMENT = 0, DOCUMENT = 1, EMPTY_ARRAY = 2,
            ARRAY = 3, EMPTY_OBJECT = 4, NAME = 5, OBJECT = 6, CLOSED = 7;
    private final Reader in;
    private final char[] buffer = new char[1024];
    private int position, limit, line = 1, column = 1;
    private boolean firstCharacter = true, lenient;
    private int[] scopes = new int[32];
    private int depth = 1;
    private JsonToken token;
    private String value;

    public JsonReader(Reader in) {
        if (in == null) throw new NullPointerException("in == null");
        this.in = in;
    }

    public void setLenient(boolean lenient) { this.lenient = lenient; }
    public boolean isLenient() { return lenient; }

    private int character() throws IOException {
        if (position == limit) {
            int count = in.read(buffer, 0, buffer.length);
            if (count == -1) return -1;
            if (count <= 0) throw new IOException("Reader returned no data");
            position = 0;
            limit = count;
        }
        return buffer[position];
    }

    private int take() throws IOException {
        int c = character();
        if (c >= 0) {
            position++;
            if (c == '\n') { line++; column = 1; }
            else column++;
        }
        return c;
    }

    private MalformedJsonException malformed(String message) {
        return new MalformedJsonException(message + " at line " + line + " column " + column);
    }

    private void requireLenient() throws IOException {
        if (!lenient) throw malformed("Use setLenient(true) to accept malformed JSON");
    }

    private int nextCharacter() throws IOException {
        while (true) {
            int c = character();
            if (firstCharacter) {
                firstCharacter = false;
                if (c == '\ufeff') { take(); continue; }
            }
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') { take(); continue; }
            if (c == '#' || c == '/') {
                requireLenient();
                take();
                if (c == '#') { skipLine(); continue; }
                c = take();
                if (c == '/') { skipLine(); continue; }
                if (c != '*') throw malformed("Expected a comment");
                int previous = 0;
                while (true) {
                    c = take();
                    if (c < 0) throw malformed("Unterminated comment");
                    if (previous == '*' && c == '/') break;
                    previous = c;
                }
                continue;
            }
            return c;
        }
    }

    private void skipLine() throws IOException {
        while (character() >= 0 && character() != '\n' && character() != '\r') take();
    }

    private void push(int scope) {
        if (depth == scopes.length) {
            int[] larger = new int[depth * 2];
            System.arraycopy(scopes, 0, larger, 0, depth);
            scopes = larger;
        }
        scopes[depth++] = scope;
    }

    public JsonToken peek() throws IOException {
        if (scopes[depth - 1] == CLOSED) throw new IllegalStateException("JsonReader is closed");
        if (token != null) return token;
        int scope = scopes[depth - 1];
        int c = nextCharacter();
        if (scope == DOCUMENT) {
            if (c < 0) return token = JsonToken.END_DOCUMENT;
            requireLenient();
        } else if (scope == EMPTY_DOCUMENT) {
            if (c < 0) throw new EOFException("End of input at line " + line + " column " + column);
            if (c != '[' && c != '{') requireLenient();
            scopes[depth - 1] = DOCUMENT;
        } else if (scope == EMPTY_OBJECT || scope == OBJECT) {
            if (c == '}') { take(); return token = JsonToken.END_OBJECT; }
            if (scope == OBJECT) {
                if (c != ',' && c != ';') throw malformed("Expected ',' or '}'");
                if (c == ';') requireLenient();
                take(); c = nextCharacter();
                if (c == '}') throw malformed("Expected a name");
            }
            if (c == '"' || c == '\'') {
                if (c == '\'') requireLenient();
                take(); value = quoted(c);
            } else {
                requireLenient();
                value = literal();
                if (value.length() == 0) throw malformed("Expected a name");
            }
            scopes[depth - 1] = NAME;
            return token = JsonToken.NAME;
        } else if (scope == NAME) {
            if (c != ':' && c != '=') throw malformed("Expected ':'");
            if (c == '=') {
                requireLenient(); take();
                if (character() == '>') take();
            } else take();
            scopes[depth - 1] = OBJECT;
            c = nextCharacter();
        } else if (scope == EMPTY_ARRAY || scope == ARRAY) {
            if (c == ']') { take(); return token = JsonToken.END_ARRAY; }
            if (scope == ARRAY) {
                if (c != ',' && c != ';') throw malformed("Expected ',' or ']' ");
                if (c == ';') requireLenient();
                take(); c = nextCharacter();
            }
            scopes[depth - 1] = ARRAY;
            if (c == ',' || c == ';' || c == ']') {
                requireLenient();
                value = "null";
                return token = JsonToken.NULL;
            }
        }
        if (c < 0) throw malformed("Expected a value");
        if (c == '[') { take(); return token = JsonToken.BEGIN_ARRAY; }
        if (c == '{') { take(); return token = JsonToken.BEGIN_OBJECT; }
        if (c == '"' || c == '\'') {
            if (c == '\'') requireLenient();
            take(); value = quoted(c);
            return token = JsonToken.STRING;
        }
        value = literal();
        if (value.length() == 0) throw malformed("Expected a value");
        if (value.equalsIgnoreCase("null")) return token = JsonToken.NULL;
        if (value.equalsIgnoreCase("true") || value.equalsIgnoreCase("false")) return token = JsonToken.BOOLEAN;
        if (number(value)) return token = JsonToken.NUMBER;
        requireLenient();
        return token = JsonToken.STRING;
    }

    private String literal() throws IOException {
        StringBuilder text = new StringBuilder();
        while (true) {
            int c = character();
            if (c < 0 || c == ' ' || c == '\t' || c == '\r' || c == '\n'
                    || c == '[' || c == ']' || c == '{' || c == '}' || c == ','
                    || c == ':' || c == ';' || c == '=' || c == '/' || c == '#'
                    || c == '\\') break;
            text.append((char) take());
        }
        return text.toString();
    }

    private String quoted(int quote) throws IOException {
        StringBuilder text = new StringBuilder();
        while (true) {
            int c = take();
            if (c < 0) throw malformed("Unterminated string");
            if (c == quote) return text.toString();
            if (c == '\\') {
                c = take();
                if (c < 0) throw malformed("Unterminated escape");
                switch (c) {
                    case 'b': c = '\b'; break;
                    case 'f': c = '\f'; break;
                    case 'n': c = '\n'; break;
                    case 'r': c = '\r'; break;
                    case 't': c = '\t'; break;
                    case 'u':
                        c = 0;
                        for (int i = 0; i < 4; i++) {
                            int digit = take();
                            int hex = digit >= '0' && digit <= '9' ? digit - '0'
                                    : digit >= 'a' && digit <= 'f' ? digit - 'a' + 10
                                    : digit >= 'A' && digit <= 'F' ? digit - 'A' + 10 : -1;
                            if (hex < 0) throw malformed("Invalid unicode escape");
                            c = c * 16 + hex;
                        }
                        break;
                    case '"': case '\\': case '/': case '\'': break;
                    default: throw malformed("Invalid escape");
                }
            }
            text.append((char) c);
        }
    }

    private static boolean number(String text) {
        int i = 0, size = text.length();
        if (text.charAt(i) == '-') i++;
        if (i == size) return false;
        char c = text.charAt(i++);
        if (c == '0') {
            if (i < size && digit(text.charAt(i))) return false;
        } else if (c >= '1' && c <= '9') {
            while (i < size && digit(text.charAt(i))) i++;
        } else return false;
        if (i < size && text.charAt(i) == '.') {
            int start = ++i;
            while (i < size && digit(text.charAt(i))) i++;
            if (i == start) return false;
        }
        if (i < size && (text.charAt(i) == 'e' || text.charAt(i) == 'E')) {
            i++;
            if (i < size && (text.charAt(i) == '+' || text.charAt(i) == '-')) i++;
            int start = i;
            while (i < size && digit(text.charAt(i))) i++;
            if (i == start) return false;
        }
        return i == size;
    }

    private static boolean digit(char c) { return c >= '0' && c <= '9'; }

    private void expect(JsonToken expected) throws IOException {
        JsonToken actual = peek();
        if (actual != expected) throw new IllegalStateException("Expected " + expected + " but was " + actual);
    }

    private void consumed() { token = null; value = null; }

    public void beginArray() throws IOException { expect(JsonToken.BEGIN_ARRAY); consumed(); push(EMPTY_ARRAY); }
    public void endArray() throws IOException { expect(JsonToken.END_ARRAY); depth--; consumed(); }
    public void beginObject() throws IOException { expect(JsonToken.BEGIN_OBJECT); consumed(); push(EMPTY_OBJECT); }
    public void endObject() throws IOException { expect(JsonToken.END_OBJECT); depth--; consumed(); }
    public boolean hasNext() throws IOException {
        JsonToken next = peek();
        return next != JsonToken.END_ARRAY && next != JsonToken.END_OBJECT;
    }
    public String nextName() throws IOException { expect(JsonToken.NAME); String result = value; consumed(); return result; }
    public String nextString() throws IOException {
        JsonToken next = peek();
        if (next != JsonToken.STRING && next != JsonToken.NUMBER) throw new IllegalStateException("Expected a string but was " + next);
        String result = value; consumed(); return result;
    }
    public boolean nextBoolean() throws IOException {
        expect(JsonToken.BOOLEAN); boolean result = value.equalsIgnoreCase("true"); consumed(); return result;
    }
    public void nextNull() throws IOException { expect(JsonToken.NULL); consumed(); }

    private String numericValue() throws IOException {
        JsonToken next = peek();
        if (next != JsonToken.NUMBER && next != JsonToken.STRING) throw new IllegalStateException("Expected a number but was " + next);
        return value;
    }

    public double nextDouble() throws IOException {
        double result = Double.parseDouble(numericValue());
        if (!lenient && (Double.isNaN(result) || Double.isInfinite(result))) throw malformed("JSON forbids NaN and infinities");
        consumed(); return result;
    }

    public long nextLong() throws IOException {
        String text = numericValue();
        long result;
        try { result = Long.parseLong(text); }
        catch (NumberFormatException e) {
            double approximate = Double.parseDouble(text);
            result = (long) approximate;
            if (Double.isNaN(approximate) || approximate >= 0x1.0p63 || approximate < -0x1.0p63
                    || result != approximate) throw new NumberFormatException("Expected a long but was " + text);
        }
        consumed(); return result;
    }

    public int nextInt() throws IOException {
        String text = numericValue();
        int result;
        try { result = Integer.parseInt(text); }
        catch (NumberFormatException e) {
            double approximate = Double.parseDouble(text);
            result = (int) approximate;
            if (Double.isNaN(approximate) || result != approximate) throw new NumberFormatException("Expected an int but was " + text);
        }
        consumed(); return result;
    }

    public void skipValue() throws IOException {
        int nesting = 0;
        do {
            JsonToken next = peek();
            if (next == JsonToken.BEGIN_ARRAY) { beginArray(); nesting++; }
            else if (next == JsonToken.BEGIN_OBJECT) { beginObject(); nesting++; }
            else if (next == JsonToken.END_ARRAY && nesting > 0) { endArray(); nesting--; }
            else if (next == JsonToken.END_OBJECT && nesting > 0) { endObject(); nesting--; }
            else if (next == JsonToken.END_ARRAY || next == JsonToken.END_OBJECT || next == JsonToken.END_DOCUMENT)
                throw new IllegalStateException("No value to skip");
            else consumed();
        } while (nesting > 0);
    }

    @Override public void close() throws IOException {
        scopes[0] = CLOSED; depth = 1; consumed(); in.close();
    }

    @Override public String toString() { return "JsonReader at line " + line + " column " + column; }
}
