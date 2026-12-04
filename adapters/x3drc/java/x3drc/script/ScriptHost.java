package x3drc.script;

import java.io.BufferedReader;
import java.io.FileDescriptor;
import java.io.FileOutputStream;
import java.io.InputStreamReader;
import java.io.PrintStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/**
 * External Script host for x3d-cpp over the X3DRC wire (stdio framing: one JSON-RPC 2.0
 * message per line). The runtime sends script.* requests and blocks its event cascade until
 * the reply; the reply's outputs are posted at the request's timestamp. While serving a
 * request a Script may call the Browser, which sends nested sai.* requests on the same wire.
 *
 * <p>Usage: java -cp host.jar:scripts x3drc.script.ScriptHost
 */
public final class ScriptHost {
  private final BufferedReader in;
  private final PrintStream wire;
  private long nextId = 1;
  private final Map<String, Instance> scripts = new HashMap<>();

  private ScriptHost(BufferedReader in, PrintStream wire) {
    this.in = in;
    this.wire = wire;
  }

  public static void main(String[] args) throws Exception {
    // The protocol owns stdout; a Script's System.out goes to stderr.
    PrintStream wire =
        new PrintStream(new FileOutputStream(FileDescriptor.out), false, StandardCharsets.UTF_8);
    System.setOut(System.err);
    BufferedReader in =
        new BufferedReader(new InputStreamReader(System.in, StandardCharsets.UTF_8), 1 << 16);
    ScriptHost host = new ScriptHost(in, wire);
    Map<String, Object> hello = new LinkedHashMap<>();
    hello.put("protocol", Map.of("min", "0.1", "max", "0.1"));
    hello.put("client", Map.of("name", "x3drc-java-script-host", "version", "0.0"));
    hello.put("want", List.of("script.host"));
    hello.put("scriptHost", Map.of("languages", List.of("java")));
    host.request("session.hello", hello);
    host.serve(-1);
  }

  // ---- wire ------------------------------------------------------------------

  private void send(Map<String, Object> msg) {
    msg.put("jsonrpc", "2.0");
    wire.print(Json.write(msg));
    wire.print('\n');
    wire.flush();
  }

  /** Send a request and serve whatever arrives until its response. */
  @SuppressWarnings("unchecked")
  Object request(String method, Map<String, Object> params) {
    long id = nextId++;
    Map<String, Object> msg = new LinkedHashMap<>();
    msg.put("id", (double) id);
    msg.put("method", method);
    msg.put("params", params);
    send(msg);
    Map<String, Object> response = serve(id);
    Object err = response.get("error");
    if (err != null) {
      Map<String, Object> e = (Map<String, Object>) err;
      Object data = e.get("data");
      String kind = data instanceof Map ? (String) ((Map<String, Object>) data).get("kind") : "";
      throw new SaiException(((Number) e.get("code")).intValue(), kind, (String) e.get("message"));
    }
    return response.get("result");
  }

  /**
   * Read messages, dispatching requests and notifications, until the response with id
   * `waitFor` arrives (returned), or forever when waitFor is negative. Requests that arrive
   * while waiting are served re-entrantly: the runtime may call back while it serves us.
   */
  @SuppressWarnings("unchecked")
  private Map<String, Object> serve(long waitFor) {
    try {
      String line;
      while ((line = in.readLine()) != null) {
        Map<String, Object> msg = (Map<String, Object>) Json.parse(line);
        Object method = msg.get("method");
        if (method != null) {
          dispatch((String) method, (Map<String, Object>) msg.get("params"), msg.get("id"));
          continue;
        }
        Object id = msg.get("id");
        if (waitFor >= 0 && id instanceof Number && ((Number) id).longValue() == waitFor)
          return msg;
      }
    } catch (java.io.IOException e) {
      // fall through: the runtime went away
    }
    System.exit(0);
    return null;
  }

  private void dispatch(String method, Map<String, Object> params, Object id) {
    Map<String, Object> reply = new LinkedHashMap<>();
    reply.put("id", id);
    try {
      Object result = handle(method, params);
      if (id == null) return; // notification
      reply.put("result", result);
    } catch (Throwable t) {
      if (id == null) return;
      Map<String, Object> err = new LinkedHashMap<>();
      err.put("code", -32030.0);
      err.put("message", t.toString());
      err.put("data", Map.of("kind", "script_error"));
      reply.put("error", err);
    }
    send(reply);
  }

  @SuppressWarnings("unchecked")
  private Object handle(String method, Map<String, Object> p) throws Exception {
    String sid = (String) p.get("script");
    if (method.equals("script.load")) {
      Instance s = new Instance(sid, p);
      scripts.put(sid, s);
      // Hooks the program does not override cost the runtime no round trip.
      List<Object> hooks = new ArrayList<>();
      for (String h : new String[] {"initialize", "prepareEvents", "eventsProcessed", "shutdown"})
        if (overrides(s.impl.getClass(), h)) hooks.add(h);
      return Map.of("hooks", hooks);
    }
    Instance s = scripts.get(sid);
    if (s == null) throw new IllegalStateException("unknown script " + sid);
    double time = p.get("time") instanceof Number ? ((Number) p.get("time")).doubleValue() : 0;
    s.begin(time);
    List<Object> outputs;
    try {
      switch (method) {
        case "script.initialize": s.impl.initialize(); break;
        case "script.prepareEvents": s.impl.prepareEvents(); break;
        case "script.eventsProcessed": s.impl.eventsProcessed(); break;
        case "script.shutdown": s.impl.shutdown(); scripts.remove(sid); break;
        case "script.invoke": s.invoke((String) p.get("field"), p.get("value"), time); break;
        case "script.fieldChanged": s.fieldChanged((String) p.get("field"), p.get("value")); break;
        default: throw new IllegalArgumentException("unknown method " + method);
      }
    } finally {
      outputs = s.end();
    }
    Map<String, Object> result = new LinkedHashMap<>();
    result.put("outputs", outputs);
    return result;
  }

  private static boolean overrides(Class<?> cls, String method) {
    try {
      return !cls.getMethod(method).isDefault();
    } catch (NoSuchMethodException e) {
      return false;
    }
  }

  // ---- values ------------------------------------------------------------------

  static Object normalize(Object v) {
    if (v instanceof Integer || v instanceof Long || v instanceof Float) return ((Number) v).doubleValue();
    if (v instanceof float[]) {
      float[] f = (float[]) v;
      double[] d = new double[f.length];
      for (int k = 0; k < f.length; k++) d[k] = f[k];
      v = d;
    }
    if (v instanceof double[]) {
      List<Object> l = new ArrayList<>();
      for (double d : (double[]) v) l.add(d);
      return l;
    }
    return v;
  }

  static double[] doubles(Object v) {
    List<?> l = (List<?>) v;
    double[] d = new double[l.size()];
    for (int k = 0; k < d.length; k++) d[k] = ((Number) l.get(k)).doubleValue();
    return d;
  }

  // ---- one loaded Script ---------------------------------------------------------

  final class Instance implements Browser {
    final String id;
    final X3DScriptImplementation impl;
    final Map<String, Field> fields = new LinkedHashMap<>();
    /** Outputs of each request being served, innermost first. */
    private final java.util.ArrayDeque<List<Object>> pending = new java.util.ArrayDeque<>();
    private final java.util.ArrayDeque<Double> times = new java.util.ArrayDeque<>();

    @SuppressWarnings("unchecked")
    Instance(String id, Map<String, Object> p) throws Exception {
      this.id = id;
      for (Object o : (List<Object>) p.get("fields")) {
        Map<String, Object> f = (Map<String, Object>) o;
        String name = (String) f.get("name");
        fields.put(name, new Field(this, name, (String) f.get("type"), (String) f.get("access"), f.get("value")));
      }
      Class<?> cls = Class.forName(className((String) p.get("source")));
      impl = (X3DScriptImplementation) cls.getDeclaredConstructor().newInstance();
      impl.setBrowser(this);
      impl.setFields(null, java.util.Collections.unmodifiableMap(fields));
    }

    /** "java:pkg.Name", "Name.class" or "pkg/Name.class" names the class. */
    private String className(String source) {
      String s = source.trim();
      if (s.startsWith("java:")) s = s.substring(5);
      if (s.endsWith(".class")) s = s.substring(0, s.length() - 6);
      int slash = s.lastIndexOf('/');
      if (s.contains("://") && slash >= 0) s = s.substring(slash + 1);
      return s.replace('/', '.');
    }

    void begin(double t) {
      pending.push(new ArrayList<>());
      times.push(t);
    }

    List<Object> end() {
      times.pop();
      return pending.pop();
    }

    void output(String field, Object value) {
      Map<String, Object> o = new LinkedHashMap<>();
      o.put("field", field);
      o.put("value", value);
      if (!pending.isEmpty()) pending.peek().add(o);
    }

    void invoke(String field, Object value, double t) {
      Field f = fields.get(field);
      if (f == null && field.startsWith("set_")) f = fields.get(field.substring(4));
      if (f != null) f.deliver(value, t);
    }

    void fieldChanged(String field, Object value) {
      Field f = fields.get(field);
      if (f != null) f.update(value);
    }

    private Map<String, Object> params() {
      Map<String, Object> p = new LinkedHashMap<>();
      p.put("script", id);
      return p;
    }

    @Override public double getCurrentTime() { return times.isEmpty() ? 0 : times.peek(); }

    @Override public void print(String message) {
      Map<String, Object> p = params();
      p.put("message", message);
      request("sai.print", p);
    }

    @Override @SuppressWarnings("unchecked")
    public Object getField(String node, String field) {
      Map<String, Object> p = params();
      p.put("at", node);
      p.put("field", field);
      return ((Map<String, Object>) request("sai.getField", p)).get("value");
    }

    @Override public void setField(String node, String field, Object value) {
      Map<String, Object> p = params();
      p.put("at", node);
      p.put("field", field);
      p.put("value", normalize(value));
      request("sai.setField", p);
    }

    private void route(String method, String a, String af, String b, String bf) {
      Map<String, Object> p = params();
      p.put("from", Map.of("at", a, "field", af));
      p.put("to", Map.of("at", b, "field", bf));
      request(method, p);
    }

    @Override public void addRoute(String a, String af, String b, String bf) { route("sai.addRoute", a, af, b, bf); }

    @Override public void deleteRoute(String a, String af, String b, String bf) { route("sai.deleteRoute", a, af, b, bf); }
  }
}
