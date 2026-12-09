package x3drc.script;

import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import org.web3d.x3d.sai.*;

/** The value classes of the Browser services: profiles, components, PROTO declarations, scenes. */
final class Browsers {
  private Browsers() {}

  /** createX3DFromStream reads at most this much. */
  static final int MAX_STREAM_BYTES = 64 << 20;

  /** ISO/IEC 19775-2 browser properties. */
  static final Map<String, Object> BROWSER_PROPERTIES = Map.of(
      "ABSTRACT_NODES", false,
      "CONCRETE_NODES", true,
      "EXTERNAL_INTERACTIONS", true,
      "PROTOTYPE_CREATE", false,
      "DOM_IMPORT", true,
      "XML_ENCODING", true,
      "CLASSIC_VRML_ENCODING", true,
      "BINARY_ENCODING", false);

  @SuppressWarnings("unchecked")
  static Map<String, Object> map(Object o) {
    return o instanceof Map ? (Map<String, Object>) o : Map.of();
  }

  static ComponentInfo[] components(Object wire) {
    List<ComponentInfo> out = new ArrayList<>();
    if (wire instanceof List)
      for (Object o : (List<?>) wire) {
        Map<String, Object> m = map(o);
        out.add(new Component((String) m.get("name"), (int) Fields.num(m.get("level"))));
      }
    return out.toArray(new ComponentInfo[0]);
  }

  /** The encoding a world url names by its extension. */
  static int encodingOf(String url) {
    String u = url == null ? "" : url.toLowerCase(java.util.Locale.ROOT);
    int q = u.indexOf('?');
    if (q >= 0) u = u.substring(0, q);
    if (u.endsWith(".gz")) u = u.substring(0, u.length() - 3);
    if (u.endsWith(".x3d") || u.endsWith(".x3dz")) return X3DExecutionContext.XML_ENCODING;
    if (u.endsWith(".x3dv") || u.endsWith(".x3dvz")) return X3DExecutionContext.VRML_ENCODING;
    if (u.endsWith(".wrl") || u.endsWith(".wrz")) return X3DExecutionContext.ASCII_ENCODING;
    if (u.endsWith(".x3db")) return X3DExecutionContext.BINARY_ENCODING;
    if (u.endsWith(".json") || u.endsWith(".x3dj")) return X3DExecutionContext.JSON_ENCODING;
    return X3DExecutionContext.NO_SCENE;
  }

  static NotSupportedException noProtoEdits() {
    return new NotSupportedException(
        "the runtime expands PROTO instances when the scene loads; it does not create or edit them later");
  }

  static final class FieldDef implements X3DFieldDefinition {
    final String name, type;
    final int access;

    FieldDef(String name, String type, int access) {
      this.name = name;
      this.type = type;
      this.access = access;
    }

    public String getName() { return name; }
    public int getAccessType() { return access; }
    public int getFieldType() { return Fields.typeCode(type); }
    public String getFieldTypeString() { return type; }
    @Override public String toString() { return type + " " + name; }
  }

  static final class Component implements ComponentInfo {
    final String name;
    final int level;

    Component(String name, int level) {
      this.name = name;
      this.level = level;
    }

    public String getName() { return name; }
    public int getLevel() { return level; }
    /** The component's name: the runtime keeps no separate title. */
    public String getTitle() { return name; }
    public String getProviderURL() { return ""; }
    public String toX3DString() { return "<component name='" + name + "' level='" + level + "'/>"; }
    @Override public String toString() { return name + ":" + level; }
  }

  static final class Profile implements ProfileInfo {
    final String name;
    final ComponentInfo[] components;

    Profile(String name, ComponentInfo[] components) {
      this.name = name;
      this.components = components;
    }

    public String getName() { return name; }
    /** The profile's name: the runtime keeps no separate title. */
    public String getTitle() { return name; }
    public ComponentInfo[] getComponents() { return components.clone(); }
    public String toX3DString() { return "profile='" + name + "'"; }
    @Override public String toString() { return name; }
  }

  static X3DFieldDefinition[] fields(Object wire) {
    List<X3DFieldDefinition> out = new ArrayList<>();
    if (wire instanceof List)
      for (Object o : (List<?>) wire) {
        Map<String, Object> f = map(o);
        out.add(new FieldDef((String) f.get("name"), (String) f.get("type"), Fields.access((String) f.get("access"))));
      }
    return out.toArray(new X3DFieldDefinition[0]);
  }

  static class Proto implements X3DProtoDeclaration {
    final Map<String, Object> wire;

    Proto(Map<String, Object> wire) { this.wire = wire; }

    public String getProtoName() { return (String) wire.get("name"); }
    public int[] getNodeType() { throw new NotSupportedException("getNodeType: this binding has no node type constants"); }
    public X3DFieldDefinition[] getFieldDefinitions() { return fields(wire.get("fields")); }
    public X3DProtoInstance createInstance() { throw noProtoEdits(); }
    public void dispose() {}
  }

  static final class ExternProto extends Proto implements X3DExternProtoDeclaration {
    ExternProto(Map<String, Object> wire) { super(wire); }

    public int getLoadState() {
      switch (String.valueOf(wire.get("state"))) {
        case "failed": return LOAD_FAILED;
        case "loading": return IN_PROGRESS;
        case "loaded": return LOAD_COMPLETE;
        default: return NOT_STARTED;
      }
    }

    public void loadNow() {}

    public String[] getURLs() {
      List<String> out = new ArrayList<>();
      if (wire.get("urls") instanceof List)
        for (Object o : (List<?>) wire.get("urls")) out.add((String) o);
      return out.toArray(new String[0]);
    }
  }

  /**
   * A scene a Script built (createScene, createX3DFromString and its kin): root nodes,
   * names, exports and metadata held here until replaceWorld. Its nodes are live nodes
   * of the runtime, so ROUTEs and node creation go to the running scene.
   */
  static final class Detached implements X3DScene {
    private final ScriptHost.Instance.BrowserImpl live;
    private final ProfileInfo profile;
    private final ComponentInfo[] components;
    private final List<X3DNode> roots = new ArrayList<>();
    private final Map<ScriptHost.RouteKey, X3DRoute> routes = new LinkedHashMap<>();
    private final Map<String, X3DNode> named = new LinkedHashMap<>();
    private final Map<String, String> exports = new LinkedHashMap<>();
    private final Map<String, String> meta = new LinkedHashMap<>();

    Detached(ScriptHost.Instance.BrowserImpl live, ProfileInfo profile, ComponentInfo[] components, X3DNode[] roots) {
      this.live = live;
      this.profile = profile;
      this.components = components;
      this.roots.addAll(List.of(roots));
    }

    public String getSpecificationVersion() { return "4.1"; }
    public int getEncoding() { return SCRIPTED_ENCODING; }
    /** The profile createScene named; null for a scene parsed from text. */
    public ProfileInfo getProfile() { return profile; }
    public ComponentInfo[] getComponents() { return components.clone(); }
    public String getWorldURL() { return null; }
    public X3DRoute[] getRoutes() { return routes.values().toArray(new X3DRoute[0]); }

    public X3DRoute addRoute(X3DNode from, String fromField, X3DNode to, String toField) {
      var route = live.addRoute(from, fromField, to, toField, true);
      return routes.computeIfAbsent(route.key, key -> route);
    }

    public void removeRoute(X3DRoute route) {
      routes.remove(live.removeRoute(route, true));
    }

    public String[] getProtosNames() { return new String[0]; }
    public X3DProtoDeclaration getProtoDeclaration(String name) { throw new InvalidNodeException("no PROTO " + name); }
    public void updateProtoDeclaration(String name, X3DProtoDeclaration proto) { throw noProtoEdits(); }
    public void removeProtoDeclaration(String name) { throw noProtoEdits(); }
    public String[] getExternProtoNames() { return new String[0]; }
    public X3DExternProtoDeclaration getExternProtoDeclaration(String name) { throw new InvalidNodeException("no EXTERNPROTO " + name); }
    public void updateExternProtoDeclaration(String name, X3DExternProtoDeclaration p) { throw noProtoEdits(); }
    public void removeExternProtoDeclaration(String name) { throw noProtoEdits(); }
    public X3DProtoInstance createProto(String name) { throw noProtoEdits(); }

    public String[] getNamedNodes() { return named.keySet().toArray(new String[0]); }

    public X3DNode getNamedNode(String name) {
      X3DNode n = named.get(name);
      if (n == null) throw new InvalidNodeException("no node named " + name);
      return n;
    }

    public void updateNamedNode(String name, X3DNode node) {
      if (node == null) throw new InvalidNodeException("null node");
      named.put(name, node);
    }

    public void removeNamedNode(String name) {
      if (named.remove(name) == null) throw new InvalidNodeException("no node named " + name);
    }

    public X3DNode getImportedNode(String name) { throw new InvalidNodeException("a scene built by a Script imports nothing"); }
    public void removeImportedNode(String name) { throw new InvalidNodeException("a scene built by a Script imports nothing"); }

    public void updateImportedNode(String exportedName, String importedName, X3DNode inline) {
      throw new NotSupportedException("imports need a loaded Inline of the running scene");
    }

    public X3DNode[] getRootNodes() { return roots.toArray(new X3DNode[0]); }
    public X3DNode createNode(String name) { return live.createNode(name); }

    public void addRootNode(X3DNode node) {
      if (node == null) throw new InvalidNodeException("null node");
      if (!roots.contains(node)) roots.add(node);
    }

    public void removeRootNode(X3DNode node) { roots.remove(node); }

    public void addMetaData(String name, String value) { meta.put(name, value); }
    public Map<String, String> getMetaData() { return new LinkedHashMap<>(meta); }
    public void removeMetaData(String name) { meta.remove(name); }

    public X3DNode getExportedNode(String name) {
      String local = exports.get(name);
      if (local == null) throw new InvalidNodeException("no exported node " + name);
      return getNamedNode(local);
    }

    public String[] getExportedNodes() { return exports.keySet().toArray(new String[0]); }

    public void updateExportedNode(String localName, String exportName) {
      getNamedNode(localName);
      exports.put(exportName, localName);
    }

    public void removeExportedNode(String name) {
      if (exports.remove(name) == null) throw new InvalidNodeException("no exported node " + name);
    }
  }
}
