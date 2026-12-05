package x3drc.script;

import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/** Minimal JSON for the X3DRC wire: objects as LinkedHashMap, arrays as List, numbers as Double. */
final class Json {
  /** Nesting past this is refused instead of overflowing the stack. */
  static final int MAX_DEPTH = 256;
  private final String s;
  private int i;
  private int depth;

  private Json(String s) { this.s = s; }

  static Object parse(String text) {
    Json p = new Json(text);
    Object v = p.value();
    p.ws();
    if (p.i != p.s.length()) throw new IllegalArgumentException("trailing JSON at " + p.i);
    return v;
  }

  private void ws() {
    while (i < s.length() && Character.isWhitespace(s.charAt(i))) i++;
  }

  private Object value() {
    ws();
    char c = s.charAt(i);
    if (c == '{' || c == '[') {
      if (++depth > MAX_DEPTH) throw new IllegalArgumentException("JSON nested deeper than " + MAX_DEPTH);
      Object v = c == '{' ? object() : array();
      depth--;
      return v;
    }
    if (c == '"') return string();
    if (s.startsWith("true", i)) { i += 4; return Boolean.TRUE; }
    if (s.startsWith("false", i)) { i += 5; return Boolean.FALSE; }
    if (s.startsWith("null", i)) { i += 4; return null; }
    int start = i;
    while (i < s.length() && "+-0123456789.eE".indexOf(s.charAt(i)) >= 0) i++;
    return Double.parseDouble(s.substring(start, i));
  }

  private Map<String, Object> object() {
    Map<String, Object> m = new LinkedHashMap<>();
    i++;
    ws();
    if (s.charAt(i) == '}') { i++; return m; }
    while (true) {
      ws();
      String k = string();
      ws();
      i++; // ':'
      m.put(k, value());
      ws();
      if (s.charAt(i++) == '}') return m;
    }
  }

  private List<Object> array() {
    List<Object> a = new ArrayList<>();
    i++;
    ws();
    if (s.charAt(i) == ']') { i++; return a; }
    while (true) {
      a.add(value());
      ws();
      if (s.charAt(i++) == ']') return a;
    }
  }

  private String string() {
    StringBuilder b = new StringBuilder();
    i++;
    while (true) {
      char c = s.charAt(i++);
      if (c == '"') return b.toString();
      if (c != '\\') { b.append(c); continue; }
      char e = s.charAt(i++);
      switch (e) {
        case 'n': b.append('\n'); break;
        case 't': b.append('\t'); break;
        case 'r': b.append('\r'); break;
        case 'b': b.append('\b'); break;
        case 'f': b.append('\f'); break;
        case 'u': b.append((char) Integer.parseInt(s.substring(i, i + 4), 16)); i += 4; break;
        default: b.append(e);
      }
    }
  }

  static String write(Object v) {
    StringBuilder b = new StringBuilder();
    write(b, v);
    return b.toString();
  }

  private static void write(StringBuilder b, Object v) {
    if (v == null) { b.append("null"); return; }
    if (v instanceof String) { quote(b, (String) v); return; }
    if (v instanceof Boolean) { b.append(v); return; }
    if (v instanceof Number) { number(b, ((Number) v).doubleValue()); return; }
    if (v instanceof Map) {
      b.append('{');
      boolean first = true;
      for (Map.Entry<?, ?> e : ((Map<?, ?>) v).entrySet()) {
        if (!first) b.append(',');
        first = false;
        quote(b, e.getKey().toString());
        b.append(':');
        write(b, e.getValue());
      }
      b.append('}');
      return;
    }
    if (v instanceof List) {
      b.append('[');
      boolean first = true;
      for (Object e : (List<?>) v) {
        if (!first) b.append(',');
        first = false;
        write(b, e);
      }
      b.append(']');
      return;
    }
    throw new IllegalArgumentException("not a JSON value: " + v.getClass());
  }

  /** As the runtime writes them: non-finite values as strings, -0 kept. */
  private static void number(StringBuilder b, double d) {
    if (Double.isNaN(d)) b.append("\"NaN\"");
    else if (Double.isInfinite(d)) b.append(d > 0 ? "\"Infinity\"" : "\"-Infinity\"");
    else if (d == 0 && 1 / d < 0) b.append("-0");
    else if (d == Math.rint(d) && Math.abs(d) < 1e15) b.append((long) d);
    else b.append(d);
  }

  private static void quote(StringBuilder b, String s) {
    b.append('"');
    for (int k = 0; k < s.length(); k++) {
      char c = s.charAt(k);
      if (c == '"' || c == '\\') b.append('\\').append(c);
      else if (c == '\n') b.append("\\n");
      else if (c < 0x20) b.append(String.format("\\u%04x", (int) c));
      else b.append(c);
    }
    b.append('"');
  }
}
