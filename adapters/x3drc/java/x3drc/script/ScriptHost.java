package x3drc.script;

import java.io.BufferedReader;
import java.io.FileDescriptor;
import java.io.FileOutputStream;
import java.io.InputStreamReader;
import java.io.PrintStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Base64;
import java.util.Collections;
import java.util.HashMap;
import java.util.Iterator;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import org.web3d.x3d.sai.*;

/**
 * External Script host for x3d-cpp over the X3DRC wire (stdio framing: one JSON-RPC 2.0
 * message per line). The runtime sends script.* requests and blocks its event cascade until
 * the reply; the reply's outputs are posted at the request's timestamp. While serving a
 * request a Script may use the Browser and other nodes' fields, which send nested sai.*
 * requests on the same wire. Scripts are written against org.web3d.x3d.sai.
 *
 * <p>Usage: java -cp host-classes x3drc.script.ScriptHost
 */
public final class ScriptHost {
  /** The version of the Script host wire this host speaks (docs/wiki/reference/script-host-wire.md). */
  private static final String PROTOCOL = "0.1";

  private final BufferedReader in;
  private final PrintStream wire;
  private final Thread mainThread = Thread.currentThread();
  private long nextId = 1;
  private final Map<String, Instance> scripts = new HashMap<>();

  /** A runtime request being served, innermost first. */
  private static final class Frame {
    final Instance script;
    final Object callId;
    final LinkedHashMap<String, Object> outputs = new LinkedHashMap<>();

    Frame(Instance script, Object callId) {
      this.script = script;
      this.callId = callId;
    }
  }

  private final ArrayDeque<Frame> frames = new ArrayDeque<>();

  private ScriptHost(BufferedReader in, PrintStream wire) {
    this.in = in;
    this.wire = wire;
  }

  public static void main(String[] args) {
    // The protocol owns stdin and stdout; a Script's System.out goes to stderr and its System.in is empty.
    PrintStream wire = new PrintStream(new FileOutputStream(FileDescriptor.out), false, StandardCharsets.UTF_8);
    System.setOut(System.err);
    BufferedReader in = new BufferedReader(new InputStreamReader(System.in, StandardCharsets.UTF_8), 1 << 16);
    System.setIn(java.io.InputStream.nullInputStream());
    ScriptHost host = new ScriptHost(in, wire);
    Map<String, Object> hello = new LinkedHashMap<>();
    hello.put("protocol", Map.of("min", PROTOCOL, "max", PROTOCOL));
    hello.put("client", Map.of("name", "x3drc-java-script-host", "version", "0.0"));
    hello.put("want", List.of("script.host"));
    hello.put("scriptHost", Map.of("languages", List.of("java")));
    try {
      Object protocol = Browsers.map(host.request("session.hello", hello)).get("protocol");
      if (!PROTOCOL.equals(protocol)) throw new SaiError(0, "", "the runtime answered with version " + protocol);
    } catch (SaiError e) {
      System.err.println("x3drc-script-host speaks Script host wire " + PROTOCOL + ": " + e.getMessage());
      System.exit(1);
    }
    host.serve(-1);
  }

  // ---- wire ------------------------------------------------------------------

  private void send(Map<String, Object> msg) {
    msg.put("jsonrpc", "2.0");
    wire.print(Json.write(msg));
    wire.print('\n');
    wire.flush();
  }

  /** The runtime's canonical identity for a route, independent of alias spelling. */
  record RouteKey(String source, String fromField, String destination, String toField) {
    static RouteKey fromReply(Object reply) {
      Map<String, Object> route = Browsers.map(reply);
      Map<String, Object> from = Browsers.map(route.get("from")), to = Browsers.map(route.get("to"));
      return new RouteKey((String) from.get("at"), (String) from.get("field"),
          (String) to.get("at"), (String) to.get("field"));
    }
  }

  /** A runtime error answer to a nested request. */
  static final class SaiError extends RuntimeException {
    final int code;
    final String kind;

    SaiError(int code, String kind, String message) {
      super(message);
      this.code = code;
      this.kind = kind;
    }

    /** The SAI exception a Script sees. */
    X3DException toSai() {
      switch (kind == null ? "" : kind) {
        case "denied": case "access": return new InvalidWritableFieldException(getMessage());
        case "not_found": return new InvalidFieldException(getMessage());
        case "stale_handle": return new InvalidNodeException(getMessage());
        case "invalid_value": return new InvalidFieldValueException(getMessage());
        case "type_mismatch": return new InvalidRouteException(getMessage());
        case "not_in_callback": return new InvalidOperationTimingException(getMessage());
        default: return new X3DException(getMessage());
      }
    }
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
      throw new SaiError(((Number) e.get("code")).intValue(), kind, (String) e.get("message"));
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
        Map<String, Object> msg;
        try {
          msg = (Map<String, Object>) Json.parse(line);
        } catch (RuntimeException e) {
          Map<String, Object> reply = new LinkedHashMap<>();
          reply.put("id", null);
          reply.put("error", Map.of("code", -32700.0, "message", "parse error: " + e));
          send(reply);
          continue;
        }
        Object method = msg.get("method");
        if (method instanceof String) {
          Object params = msg.get("params");
          dispatch((String) method, params instanceof Map ? (Map<String, Object>) params : Map.of(), msg.get("id"));
          continue;
        }
        Object id = msg.get("id");
        if (waitFor >= 0 && id instanceof Number && ((Number) id).longValue() == waitFor) return msg;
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
      Object result = handle(method, params, id);
      if (id == null) return; // notification
      reply.put("result", result);
    } catch (Throwable t) {
      if (id == null) return;
      Map<String, Object> err = new LinkedHashMap<>();
      err.put("code", -32030.0);
      err.put("message", Failure.describe(t));
      err.put("data", Map.of("kind", "script_error"));
      reply.put("error", err);
    }
    send(reply);
  }

  private Object handle(String method, Map<String, Object> p, Object id) throws Exception {
    String sid = (String) p.get("script");
    double time = p.get("time") instanceof Number ? ((Number) p.get("time")).doubleValue() : 0;
    if (method.equals("script.load")) {
      if (scripts.containsKey(sid)) throw new IllegalStateException("script " + sid + " is loaded");
      Instance s = new Instance(sid, p);
      frames.push(new Frame(s, id));
      try {
        s.load(p);
      } finally {
        frames.pop();
      }
      scripts.put(sid, s);
      List<Object> hooks = new ArrayList<>(List.of("initialize", "eventsProcessed"));
      if (s.impl instanceof X3DPerFrameObserverScript) hooks.add("prepareEvents");
      return Map.of("hooks", hooks);
    }
    Instance s = scripts.get(sid);
    // A Script whose load failed is shut down too; it has nothing to do here.
    if (s == null && method.equals("script.shutdown")) return Map.of("outputs", List.of());
    if (s == null) throw new IllegalStateException("unknown script " + sid);
    if (method.equals("script.fieldChanged")) {
      s.fieldChanged((String) p.get("field"), p.get("value"));
      return null;
    }
    Frame f = new Frame(s, id);
    frames.push(f);
    try {
      switch (method) {
        case "script.initialize": s.impl.initialize(); break;
        case "script.prepareEvents": ((X3DPerFrameObserverScript) s.impl).prepareEvents(); break;
        case "script.eventsProcessed": s.impl.eventsProcessed(); break;
        case "script.shutdown":
          scripts.remove(sid);
          s.impl.shutdown();
          break;
        case "script.invoke": s.invoke((String) p.get("field"), p.get("value"), time); break;
        case "script.notify": s.notify(((Number) p.get("watch")).longValue(), time); break;
        default: throw new IllegalArgumentException("unknown method " + method);
      }
    } finally {
      frames.pop();
    }
    // One output per field: the last value, at the position of its first write.
    List<Object> outputs = new ArrayList<>();
    for (Map.Entry<String, Object> e : f.outputs.entrySet()) {
      Map<String, Object> o = new LinkedHashMap<>();
      o.put("field", e.getKey());
      o.put("value", e.getValue());
      outputs.add(o);
    }
    return Map.of("outputs", outputs);
  }

  /** The innermost request served for `s`, checked for thread and timing. */
  private Frame frameOf(Instance s) {
    if (Thread.currentThread() != mainThread)
      throw new InvalidOperationTimingException("SAI calls must come from the thread that delivers events");
    for (Iterator<Frame> it = frames.iterator(); it.hasNext(); ) {
      Frame f = it.next();
      if (f.script == s) return f;
    }
    throw new InvalidOperationTimingException("SAI calls are valid only while the Script handles an event");
  }

  // ---- one loaded Script ---------------------------------------------------------

  final class Instance implements Fields.Backing {
    final String id;
    X3DScriptImplementation impl;
    final Map<String, Fields.Base> fields = new LinkedHashMap<>();
    private final Map<String, Object> values = new HashMap<>();
    final NodeRef self = new NodeRef("$self", "Script");
    private final Map<String, NodeRef> nodes = new HashMap<>();
    private final String browserName, browserVersion;
    final BrowserImpl browser = new BrowserImpl();

    @SuppressWarnings("unchecked")
    Instance(String id, Map<String, Object> p) {
      this.id = id;
      Map<String, Object> b = p.get("browser") instanceof Map ? (Map<String, Object>) p.get("browser") : Map.of();
      browserName = String.valueOf(b.getOrDefault("name", ""));
      browserVersion = String.valueOf(b.getOrDefault("version", ""));
      for (Object o : (List<Object>) p.get("fields")) {
        Map<String, Object> f = (Map<String, Object>) o;
        String name = (String) f.get("name");
        fields.put(name, Fields.make(name, (String) f.get("type"), Fields.access((String) f.get("access")), this));
        // A field declared without a value holds its type's default.
        values.put(name, f.containsKey("value") ? f.get("value") : f.get("default"));
      }
    }

    void load(Map<String, Object> p) throws Exception {
      Class<?> cls;
      if (p.get("classBytes") instanceof String) {
        byte[] bytes = Base64.getDecoder().decode((String) p.get("classBytes"));
        cls = new ScriptClassLoader(this, bytes).main();
      } else if (p.get("className") instanceof String) {
        // A class on the host's own classpath, which the operator chose.
        String name = (String) p.get("className");
        try {
          cls = Class.forName(name, false, ScriptHost.class.getClassLoader());
        } catch (ClassNotFoundException e) {
          throw new LoadFailure("no class " + name + " on the host's classpath (--java-classpath adds to it)");
        }
      } else {
        throw new IllegalArgumentException("a Java Script needs a .class url or java:ClassName");
      }
      // Check before anything of the class runs: static initializers and constructors too.
      if (!X3DScriptImplementation.class.isAssignableFrom(cls))
        throw new LoadFailure(cls.getName() + " does not implement X3DScriptImplementation");
      try {
        impl = (X3DScriptImplementation) cls.getDeclaredConstructor().newInstance();
      } catch (NoSuchMethodException | IllegalAccessException | InstantiationException e) {
        throw new LoadFailure(cls.getName() + " must be a public, non-abstract class with a public constructor that takes no arguments");
      }
      impl.setBrowser(browser);
      impl.setFields(self, Collections.unmodifiableMap(new LinkedHashMap<String, X3DField>(fields)));
    }

    void invoke(String field, Object value, double time) {
      Fields.Base f = fields.get(field);
      if (f == null && field.startsWith("set_")) f = fields.get(field.substring(4));
      if (f == null) return;
      values.put(f.name, value);
      X3DFieldEvent ev = new X3DFieldEvent(f, time, f.getUserData());
      for (X3DFieldEventListener l : new ArrayList<>(f.listeners)) l.readableFieldChanged(ev);
    }

    /** Fields of other nodes with listeners, by the runtime's watch id. */
    private final Map<Long, Fields.Base> watched = new HashMap<>();

    void notify(long watch, double time) {
      Fields.Base f = watched.get(watch);
      if (f == null) return;
      X3DFieldEvent ev = new X3DFieldEvent(f, time, f.getUserData());
      for (X3DFieldEventListener l : new ArrayList<>(f.listeners)) l.readableFieldChanged(ev);
    }

    void fieldChanged(String field, Object value) {
      if (fields.containsKey(field)) values.put(field, value);
    }

    /** A nested request for this Script, within its current call. */
    Object sai(String method, Map<String, Object> params) {
      Frame f = frameOf(this);
      params.put("script", id);
      params.put("call", f.callId);
      try {
        return request(method, params);
      } catch (SaiError e) {
        boolean reads = method.equals("sai.getField") || method.equals("sai.watch");
        if (reads && "access".equals(e.kind)) throw new InvalidReadableFieldException(e.getMessage());
        throw e.toSai();
      }
    }

    // Fields.Backing for the Script's own fields: local values, writes become outputs.

    @Override public Object get(Fields.Base f) {
      frameOf(this);
      return values.get(f.name);
    }

    @Override public void set(Fields.Base f, Object wire) {
      Frame frame = frameOf(this);
      if (!f.isWritable())
        throw new InvalidWritableFieldException(f.name + " is not an outputOnly or inputOutput field");
      values.put(f.name, wire);
      frame.outputs.put(f.name, wire);
    }

    @Override public boolean local() { return true; }

    @Override public void watch(Fields.Base f, boolean on) {}

    @Override public X3DNode node(Object wire) {
      String h = Fields.refHandle(wire);
      return h == null ? null : nodeRef(h, null);
    }

    @Override public Object ref(X3DNode node) {
      if (node == null) return null;
      if (!(node instanceof NodeRef)) throw new InvalidNodeException("not a node of this browser");
      return Map.of("$ref", ((NodeRef) node).handle());
    }

    private String selfHandle;

    /** The one NodeRef of a node, so that a Script can compare nodes with ==. */
    NodeRef nodeRef(String handle, String type) {
      NodeRef known = nodes.get(handle);
      if (known != null) return known;
      if (selfHandle == null) selfHandle = self.handle();
      if (handle.equals(selfHandle)) return self;
      NodeRef made = new NodeRef("$" + handle, type);
      nodes.put(handle, made);
      return made;
    }

    /** A node of the runtime, by address: "$self" or "$n-…". */
    final class NodeRef implements X3DScriptNode, X3DProtoInstance, X3DMetadataObject, Fields.Backing {
      final String at;
      private String type;
      private boolean disposed;
      private final Map<String, Fields.Base> remote = new HashMap<>();

      private void live() {
        if (disposed) throw new InvalidNodeException("the node handle was disposed");
      }

      @Override public X3DFieldDefinition[] getFieldDefinitions() {
        live();
        return Browsers.fields(browser.call("fieldDefinitions", at));
      }

      @Override public void setMetadata(X3DMetadataObject node) { ((SFNode) getField("metadata")).setValue(node); }

      @Override public X3DMetadataObject getMetadata() { return (X3DMetadataObject) ((SFNode) getField("metadata")).getValue(); }

      @Override public void realize() { live(); }

      @Override public boolean isRealized() { return !disposed; }

      @Override public int[] getNodeType() {
        throw new NotSupportedException("getNodeType: this binding has no node type constants; use getNodeName");
      }

      @Override public int[] getImplementationTypes() { return getNodeType(); }

      @Override public void dispose() {
        if (this == self) return;
        disposed = true;
        nodes.remove(at.substring(1));
      }

      NodeRef(String at, String type) {
        this.at = at;
        this.type = type;
      }

      @SuppressWarnings("unchecked")
      String handle() {
        if (!at.equals("$self")) return at.substring(1);
        return (String) ((Map<String, Object>) sai("sai.getNode", new LinkedHashMap<>(Map.of("at", at)))).get("node");
      }

      @Override @SuppressWarnings("unchecked")
      public String getNodeName() {
        if (type == null)
          type = (String) ((Map<String, Object>) sai("sai.getNode", new LinkedHashMap<>(Map.of("at", at)))).get("type");
        return type;
      }

      @Override @SuppressWarnings("unchecked")
      public X3DField getField(String name) {
        live();
        if (this == self) {
          Fields.Base f = fields.get(name);
          if (f != null) return f;
        }
        Fields.Base f = remote.get(name);
        if (f != null) return f;
        Map<String, Object> info =
            (Map<String, Object>) sai("sai.fieldInfo", new LinkedHashMap<>(Map.of("at", at, "field", name)));
        f = Fields.make((String) info.get("name"), (String) info.get("type"), Fields.access((String) info.get("access")), this);
        remote.put(name, f);
        return f;
      }

      // Fields.Backing for another node's fields: each access is a nested request.

      @Override @SuppressWarnings("unchecked")
      public Object get(Fields.Base f) {
        return ((Map<String, Object>) sai("sai.getField", new LinkedHashMap<>(Map.of("at", at, "field", f.name)))).get("value");
      }

      @Override public void set(Fields.Base f, Object wire) {
        if (!f.isWritable())
          throw new InvalidWritableFieldException(getNodeName() + "." + f.name + " is outputOnly: only the node itself writes it");
        Map<String, Object> p = new LinkedHashMap<>();
        p.put("at", at);
        p.put("field", f.name);
        p.put("value", wire);
        sai("sai.setField", p);
      }

      @Override public boolean local() { return false; }

      private final Map<Fields.Base, Long> watchIds = new HashMap<>();

      @Override @SuppressWarnings("unchecked")
      public void watch(Fields.Base f, boolean on) {
        if (on) {
          Map<String, Object> p = new LinkedHashMap<>();
          p.put("at", at);
          p.put("field", f.name);
          long id = ((Number) ((Map<String, Object>) sai("sai.watch", p)).get("watch")).longValue();
          watchIds.put(f, id);
          watched.put(id, f);
        } else {
          Long id = watchIds.remove(f);
          if (id == null) return;
          watched.remove(id);
          sai("sai.unwatch", new LinkedHashMap<>(Map.of("watch", (double) id)));
        }
      }

      @Override public X3DNode node(Object wire) { return Instance.this.node(wire); }

      @Override public Object ref(X3DNode node) { return Instance.this.ref(node); }

      @Override public String toString() { return (type == null ? "X3DNode" : type) + "(" + at + ")"; }
    }

    final class RouteImpl implements X3DRoute {
      final NodeRef from, to;
      final String fromField, toField;
      final RouteKey key;

      RouteImpl(NodeRef from, String fromField, NodeRef to, String toField, RouteKey key) {
        this.from = from;
        this.fromField = fromField;
        this.to = to;
        this.toField = toField;
        this.key = key;
      }

      public X3DNode getSourceNode() { return from; }
      public String getSourceField() { return fromField; }
      public X3DNode getDestinationNode() { return to; }
      public String getDestinationField() { return toField; }
      @Override public String toString() { return from + "." + fromField + " TO " + to + "." + toField; }
    }

    /** The Browser, and the live scene as its execution context. */
    final class BrowserImpl implements Browser, X3DScene {
      private List<ProfileInfo> profiles;

      /** A runtime Browser service: sai.browser {op, args}; its value. */
      @SuppressWarnings("unchecked")
      Object call(String op, Object... args) {
        Map<String, Object> p = new LinkedHashMap<>();
        p.put("op", op);
        p.put("args", new ArrayList<>(java.util.Arrays.asList(args)));
        Frame f = frameOf(Instance.this);
        p.put("script", id);
        p.put("call", f.callId);
        try {
          return ((Map<String, Object>) request("sai.browser", p)).get("value");
        } catch (SaiError e) {
          if (e.code == -32601) throw new NotSupportedException(e.getMessage());
          String m = String.valueOf(e.getMessage());
          if (m.contains("INVALID_OPERATION_TIMING")) throw new InvalidOperationTimingException(m);
          if ("not_found".equals(e.kind) || "stale_handle".equals(e.kind)) throw new InvalidNodeException(m);
          if (m.contains("INVALID_NODE") || m.contains("INVALID_NAME")) throw new InvalidNodeException(m);
          throw e.toSai();
        }
      }

      @SuppressWarnings("unchecked")
      List<Object> list(Object v) { return v instanceof List ? (List<Object>) v : List.of(); }

      X3DNode[] nodeArray(Object v) {
        List<X3DNode> out = new ArrayList<>();
        for (Object o : list(v)) out.add(node(o));
        return out.toArray(new X3DNode[0]);
      }

      String[] strings(Object v) {
        List<String> out = new ArrayList<>();
        for (Object o : list(v)) out.add((String) o);
        return out.toArray(new String[0]);
      }

      Object refOf(X3DNode n) {
        if (n == null) throw new InvalidNodeException("null node");
        return ref(n);
      }

      // ---- Browser ----

      public String getName() { return browserName; }
      public String getVersion() { return browserVersion; }
      public float getCurrentSpeed() { return (float) Fields.num(call("currentSpeed")); }
      public float getCurrentFrameRate() { return (float) Fields.num(call("currentFrameRate")); }
      public String getDescription() { return (String) call("description"); }
      public void setDescription(String desc) { call("description.set", desc == null ? "" : desc); }
      public X3DExecutionContext getExecutionContext() { return this; }

      public void print(Object msg) { sai("sai.print", new LinkedHashMap<>(Map.of("message", String.valueOf(msg)))); }

      public void println(Object msg) { print(msg + "\n"); }

      public ProfileInfo[] getSupportedProfiles() { return profiles().toArray(new ProfileInfo[0]); }

      List<ProfileInfo> profiles() {
        if (profiles == null) {
          profiles = new ArrayList<>();
          for (Object o : list(call("profiles"))) {
            Map<String, Object> m = Browsers.map(o);
            profiles.add(new Browsers.Profile((String) m.get("name"), Browsers.components(m.get("components"))));
          }
        }
        return profiles;
      }

      public ProfileInfo getProfile(String name) {
        for (ProfileInfo p : profiles())
          if (p.getName().equals(name)) return p;
        throw new NotSupportedException("no profile " + name);
      }

      /** Every component at the highest level any profile holds it. */
      public ComponentInfo[] getSupportedComponents() {
        Map<String, ComponentInfo> best = new java.util.TreeMap<>();
        for (ProfileInfo p : profiles())
          for (ComponentInfo c : p.getComponents())
            best.merge(c.getName(), c, (a, b) -> a.getLevel() >= b.getLevel() ? a : b);
        return best.values().toArray(new ComponentInfo[0]);
      }

      public ComponentInfo getComponentInfo(String name, int level) {
        for (ComponentInfo c : getSupportedComponents())
          if (c.getName().equals(name) && level <= c.getLevel()) return new Browsers.Component(name, level);
        throw new NotSupportedException("component " + name + " level " + level + " is not supported");
      }

      public X3DScene createScene(ProfileInfo profile, ComponentInfo[] components) {
        return new Browsers.Detached(this, profile, components == null ? new ComponentInfo[0] : components.clone(), new X3DNode[0]);
      }

      public void replaceWorld(X3DScene scene) {
        List<Object> roots = new ArrayList<>();
        for (X3DNode n : scene.getRootNodes()) roots.add(refOf(n));
        call("replaceWorld", roots);
      }

      public void loadURL(String[] url, Map<String, Object> parameters) {
        List<Object> params = new ArrayList<>();
        if (parameters != null)
          for (Map.Entry<String, Object> e : parameters.entrySet()) params.add(e.getKey() + "=" + e.getValue());
        call("loadURL", new ArrayList<Object>(List.of((Object[]) url)), params);
      }

      public X3DScene createX3DFromString(String x3d) {
        var scene = new Browsers.Detached(this, null, new ComponentInfo[0], nodeArray(call("createX3DFromString", x3d)));
        for (Object id : list(call("created.protos"))) scene.declare(Browsers.Proto.of(this, Fields.num(id)));
        String[] names = strings(call("created.names"));
        String[] out = strings(call("created.exports")), into = strings(call("created.imports"));
        X3DNode[] nodes = nodeArray(call("created.nodes"));
        for (int i = 0; i < names.length; ++i) scene.updateNamedNode(names[i], nodes[i]);
        for (int i = 0; i + 1 < out.length; i += 2) scene.updateExportedNode(out[i + 1], out[i]);
        for (int i = 0; i + 2 < into.length; i += 3) scene.declareImport(into[i], scene.getNamedNode(into[i + 1]), into[i + 2]);
        return scene;
      }

      public X3DScene createX3DFromStream(String fileParent, java.io.InputStream is) {
        try {
          byte[] bytes = is.readNBytes(Browsers.MAX_STREAM_BYTES + 1);
          if (bytes.length > Browsers.MAX_STREAM_BYTES)
            throw new InvalidFieldValueException("createX3DFromStream: more than " + Browsers.MAX_STREAM_BYTES + " bytes");
          return createX3DFromString(new String(bytes, StandardCharsets.UTF_8));
        } catch (java.io.IOException e) {
          throw new InvalidURLException("createX3DFromStream: " + e.getMessage());
        }
      }

      public X3DScene createX3DFromURL(String[] url) {
        throw new NotSupportedException(
            "createX3DFromURL(String[]): the runtime never blocks a cascade on a fetch; use createX3DFromURL(url, node, event)");
      }

      public void createX3DFromURL(String[] url, X3DNode node, String event) {
        call("createX3DFromURL", new ArrayList<Object>(List.of((Object[]) url)), refOf(node), event);
      }

      public X3DScene importDocument(org.w3c.dom.Node element) {
        try {
          java.io.StringWriter out = new java.io.StringWriter();
          javax.xml.transform.Transformer t = javax.xml.transform.TransformerFactory.newInstance().newTransformer();
          t.setOutputProperty(javax.xml.transform.OutputKeys.OMIT_XML_DECLARATION, "yes");
          t.transform(new javax.xml.transform.dom.DOMSource(element), new javax.xml.transform.stream.StreamResult(out));
          return createX3DFromString(out.toString());
        } catch (javax.xml.transform.TransformerException e) {
          throw new InvalidFieldValueException("importDocument: " + e.getMessage());
        }
      }

      private void viewpoint(int layer, String which) { call("viewpoint", (double) layer, which); }

      public void nextViewpoint() { viewpoint(-1, "next"); }
      public void nextViewpoint(int layer) { viewpoint(layer, "next"); }
      public void previousViewpoint() { viewpoint(-1, "previous"); }
      public void previousViewpoint(int layer) { viewpoint(layer, "previous"); }
      public void firstViewpoint() { viewpoint(-1, "first"); }
      public void firstViewpoint(int layer) { viewpoint(layer, "first"); }
      public void lastViewpoint() { viewpoint(-1, "last"); }
      public void lastViewpoint(int layer) { viewpoint(layer, "last"); }

      public Map<String, Object> getRenderingProperties() { return Browsers.properties(strings(call("properties.rendering"))); }

      public Map<String, Object> getBrowserProperties() { return Browsers.BROWSER_PROPERTIES; }

      // ---- X3DExecutionContext and X3DScene: the live scene ----

      private Map<String, Object> document() { return Browsers.map(call("document")); }

      public String getSpecificationVersion() { return (String) document().get("version"); }

      public int getEncoding() { return Browsers.encodingOf(getWorldURL()); }

      public ProfileInfo getProfile() { return getProfile((String) document().get("profile")); }

      public ComponentInfo[] getComponents() { return Browsers.components(document().get("components")); }

      public String getWorldURL() { return (String) call("worldURL"); }

      public X3DRoute[] getRoutes() {
        List<X3DRoute> out = new ArrayList<>();
        for (Object o : list(call("routes"))) {
          Map<String, Object> r = Browsers.map(o), from = Browsers.map(r.get("from")), to = Browsers.map(r.get("to"));
          out.add(new RouteImpl(nodeRef((String) from.get("node"), null), (String) from.get("field"),
              nodeRef((String) to.get("node"), null), (String) to.get("field"), null));
        }
        return out.toArray(new X3DRoute[0]);
      }

      @SuppressWarnings("unchecked")
      public X3DNode getNamedNode(String name) {
        Map<String, Object> r;
        try {
          r = (Map<String, Object>) sai("sai.getNode", new LinkedHashMap<>(Map.of("at", name)));
        } catch (InvalidFieldException | InvalidWritableFieldException e) { // not_found, or a name inside an Inline
          throw new InvalidNodeException(e.getMessage());
        }
        return nodeRef((String) r.get("node"), (String) r.get("type"));
      }

      private Map<String, Object> end(X3DNode n, String field) {
        if (!(n instanceof NodeRef)) throw new InvalidNodeException("not a node of this browser");
        return Map.of("at", ((NodeRef) n).at, "field", field);
      }

      private RouteKey editRoute(String method, X3DNode from, String fromField,
          X3DNode to, String toField, boolean canonical) {
        Map<String, Object> p = new LinkedHashMap<>();
        p.put("from", end(from, fromField));
        p.put("to", end(to, toField));
        if (canonical) p.put("canonical", true);
        Object reply = sai(method, p);
        if (!canonical) return null;
        if (Browsers.map(reply).containsKey("from")) return RouteKey.fromReply(reply);
        // Protocol 0.1 runtimes predating canonical route replies still
        // provide the canonical field names through their field descriptors.
        return new RouteKey(((NodeRef) from).handle(), from.getField(fromField).getDefinition().getName(),
            ((NodeRef) to).handle(), to.getField(toField).getDefinition().getName());
      }

      public X3DRoute addRoute(X3DNode from, String fromField, X3DNode to, String toField) {
        return addRoute(from, fromField, to, toField, false);
      }

      RouteImpl addRoute(X3DNode from, String fromField, X3DNode to, String toField, boolean canonical) {
        RouteKey key = editRoute("sai.addRoute", from, fromField, to, toField, canonical);
        return new RouteImpl((NodeRef) from, fromField, (NodeRef) to, toField, key);
      }

      public void removeRoute(X3DRoute route) {
        removeRoute(route, false);
      }

      RouteKey removeRoute(X3DRoute route, boolean canonical) {
        return editRoute("sai.deleteRoute", route.getSourceNode(), route.getSourceField(),
            route.getDestinationNode(), route.getDestinationField(), canonical);
      }

      private List<Browsers.Proto> protos(boolean extern) {
        List<Browsers.Proto> out = new ArrayList<>();
        for (Object id : list(call("protos", extern)))
          out.add(extern ? new Browsers.ExternProto(this, Fields.num(id)) : new Browsers.Proto(this, Fields.num(id)));
        return out;
      }

      private Browsers.Proto proto(String name, boolean extern) {
        for (Browsers.Proto p : protos(extern))
          if (name.equals(p.getProtoName())) return p;
        throw new InvalidNodeException("no " + (extern ? "EXTERNPROTO " : "PROTO ") + name);
      }

      private String[] protoNames(boolean extern) {
        return protos(extern).stream().map(Browsers.Proto::getProtoName).toArray(String[]::new);
      }

      X3DProtoInstance protoInstance(double id) { return (X3DProtoInstance) node(call("proto.create", id)); }

      public String[] getProtosNames() { return protoNames(false); }
      public X3DProtoDeclaration getProtoDeclaration(String name) { return proto(name, false); }
      public String[] getExternProtoNames() { return protoNames(true); }

      public X3DExternProtoDeclaration getExternProtoDeclaration(String name) {
        return (Browsers.ExternProto) proto(name, true);
      }

      public void updateProtoDeclaration(String name, X3DProtoDeclaration p) {
        call("protos.update", name, Browsers.known(p, false).id);
      }

      public void removeProtoDeclaration(String name) { call("protos.remove", name, false); }

      public void updateExternProtoDeclaration(String name, X3DExternProtoDeclaration p) {
        call("protos.update", name, Browsers.known(p, true).id);
      }

      public void removeExternProtoDeclaration(String name) { call("protos.remove", name, true); }

      public X3DProtoInstance createProto(String name) {
        for (boolean extern : new boolean[] {false, true})
          for (Browsers.Proto p : protos(extern))
            if (name.equals(p.getProtoName())) return p.createInstance();
        throw new InvalidNodeException("no PROTO " + name);
      }

      public String[] getNamedNodes() { return strings(call("namedNodes")); }

      X3DNode exportedByInline(X3DNode inline, String name) { return node(call("inline.exported", refOf(inline), name)); }

      public X3DNode getImportedNode(String name) { return node(call("importedNode", name)); }

      public void removeImportedNode(String importName) { call("removeImportedNode", importName); }

      public void updateImportedNode(String exportedName, String importedName, X3DNode inline) {
        call("updateImportedNode", exportedName, importedName, refOf(inline));
      }

      public void updateNamedNode(String nodeName, X3DNode node) { call("updateNamedNode", nodeName, refOf(node)); }

      public void removeNamedNode(String name) { call("removeNamedNode", name); }

      public X3DNode[] getRootNodes() { return nodeArray(call("rootNodes")); }

      public X3DNode createNode(String name) { return node(call("createNode", name)); }

      public void addMetaData(String name, String value) { call("addMetaData", name, value); }

      public Map<String, String> getMetaData() {
        Map<String, String> out = new LinkedHashMap<>();
        for (Object o : list(document().get("meta"))) {
          List<Object> pair = list(o);
          out.put((String) pair.get(0), (String) pair.get(1));
        }
        return out;
      }

      public void removeMetaData(String name) { call("removeMetaData", name); }

      public X3DNode getExportedNode(String name) { return node(call("exportedNode", name)); }

      public String[] getExportedNodes() { return strings(call("exportedNodes")); }

      public void updateExportedNode(String localName, String exportName) { call("updateExportedNode", localName, exportName); }

      public void removeExportedNode(String name) { call("removeExportedNode", name); }

      public void addRootNode(X3DNode node) { call("addRootNode", refOf(node)); }

      public void removeRootNode(X3DNode node) { call("removeRootNode", refOf(node)); }
    }
  }

  // ---- class loading ------------------------------------------------------------

  /**
   * One per Script loaded from class bytes. The SAI interfaces and the JDK come from the
   * host; every other class the program needs is fetched by the runtime, through its own
   * asset resolver, from next to the Script's url (sai.loadClass).
   */
  static final class ScriptClassLoader extends ClassLoader {
    private final Instance script;
    private final String mainPackage;
    private final Class<?> main;

    ScriptClassLoader(Instance script, byte[] bytes) {
      super(ScriptHost.class.getClassLoader());
      this.script = script;
      String name = ClassFile.thisClass(bytes);
      int dot = name.lastIndexOf('.');
      mainPackage = dot < 0 ? "" : name.substring(0, dot);
      main = defineClass(name, bytes, 0, bytes.length);
    }

    Class<?> main() { return main; }

    @Override protected Class<?> findClass(String name) throws ClassNotFoundException {
      try {
        @SuppressWarnings("unchecked")
        Map<String, Object> r = (Map<String, Object>) script.sai("sai.loadClass",
            new LinkedHashMap<>(Map.of("path", relativePath(mainPackage, name))));
        byte[] bytes = Base64.getDecoder().decode((String) r.get("bytes"));
        return defineClass(name, bytes, 0, bytes.length);
      } catch (X3DException e) {
        throw new ClassNotFoundException(name, e);
      }
    }

    /** The path of class `name` relative to the directory of a class in `fromPackage`. */
    static String relativePath(String fromPackage, String name) {
      String[] from = fromPackage.isEmpty() ? new String[0] : fromPackage.split("\\.");
      String[] to = name.split("\\.");
      int common = 0;
      while (common < from.length && common < to.length - 1 && from[common].equals(to[common])) common++;
      StringBuilder b = new StringBuilder();
      for (int i = common; i < from.length; i++) b.append("../");
      for (int i = common; i < to.length - 1; i++) b.append(to[i]).append('/');
      return b.append(to[to.length - 1]).append(".class").toString();
    }
  }

  /** Reads this_class from a class file, so the loader knows the package before defining. */
  static final class ClassFile {
    static String thisClass(byte[] b) {
      java.nio.ByteBuffer in = java.nio.ByteBuffer.wrap(b);
      if (in.getInt() != 0xCAFEBABE) throw new ClassFormatError("not a class file");
      in.getInt(); // minor, major
      int count = in.getShort() & 0xFFFF;
      String[] utf8 = new String[count];
      int[] classNameIndex = new int[count];
      for (int i = 1; i < count; i++) {
        int tag = in.get() & 0xFF;
        switch (tag) {
          case 1: {
            byte[] s = new byte[in.getShort() & 0xFFFF];
            in.get(s);
            utf8[i] = new String(s, StandardCharsets.UTF_8);
            break;
          }
          case 7: classNameIndex[i] = in.getShort() & 0xFFFF; break;
          case 8: case 16: case 19: case 20: in.getShort(); break;
          case 15: in.get(); in.getShort(); break;
          case 3: case 4: case 9: case 10: case 11: case 12: case 17: case 18: in.getInt(); break;
          case 5: case 6: in.getLong(); i++; break;
          default: throw new ClassFormatError("constant pool tag " + tag);
        }
      }
      in.getShort(); // access flags
      int thisClass = in.getShort() & 0xFFFF;
      return utf8[classNameIndex[thisClass]].replace('/', '.');
    }
  }
}
