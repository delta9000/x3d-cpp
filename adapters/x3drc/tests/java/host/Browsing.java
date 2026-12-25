import java.awt.image.BufferedImage;
import java.io.ByteArrayInputStream;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.Map;
import java.util.TreeMap;
import javax.xml.parsers.DocumentBuilderFactory;
import org.web3d.x3d.sai.*;

/**
 * On set_in: runs the Browser, execution-context and scene services and writes one
 * "name=result" entry each to report, "name!Exception" when the call throws.
 */
public class Browsing extends Base {
  private final Map<String, String> report = new TreeMap<>();

  interface Check {
    Object run() throws Exception;
  }

  private void check(String name, Check c) {
    try {
      report.put(name, String.valueOf(c.run()));
    } catch (Exception e) {
      report.put(name, "!" + e.getClass().getSimpleName());
    }
  }

  private static String names(X3DFieldDefinition[] defs) {
    StringBuilder b = new StringBuilder();
    for (X3DFieldDefinition d : defs)
      b.append(d.getName()).append(':').append(d.getFieldType()).append(':').append(d.getAccessType()).append(' ');
    return b.toString().trim();
  }

  public void initialize() {
    on("set_in", e -> run());
  }

  private void run() {
    X3DScene scene = (X3DScene) browser.getExecutionContext();
    check("speed", () -> browser.getCurrentSpeed());
    check("frameRate", () -> browser.getCurrentFrameRate() >= 0);
    check("profiles", () -> browser.getSupportedProfiles().length);
    check("interchangeHasCore", () -> Arrays.stream(browser.getProfile("Interchange").getComponents())
        .anyMatch(c -> c.getName().equals("Core")));
    check("unknownProfile", () -> browser.getProfile("Nope"));
    check("component", () -> browser.getComponentInfo("Grouping", 1).toX3DString());
    check("componentTooHigh", () -> browser.getComponentInfo("Grouping", 99));
    check("properties", () -> browser.getBrowserProperties().get("DOM_IMPORT"));
    check("external", () -> browser.getBrowserProperties().get("EXTERNAL_INTERACTIONS"));
    check("rendering", () -> {
      Map<String, Object> p = browser.getRenderingProperties();
      return p.isEmpty() ? "none" : p.get("MaxTextureSize") + "|" + ((Integer) p.get("TextureUnits") + 1) + "|"
          + p.get("AntiAliased").equals(true);
    });
    check("description", () -> {
      String before = browser.getDescription();
      browser.setDescription("from Java");
      return before + "|" + browser.getDescription();
    });
    check("profile", () -> scene.getProfile().getName());
    check("version", () -> scene.getSpecificationVersion());
    check("components", () -> scene.getComponents().length);
    check("named", () -> String.join(",", scene.getNamedNodes()));
    check("routes", () -> {
      StringBuilder b = new StringBuilder();
      for (X3DRoute r : scene.getRoutes())
        b.append(r.getSourceNode().getNodeName()).append('.').append(r.getSourceField()).append("->")
            .append(r.getDestinationField()).append(' ');
      return b.toString().trim();
    });
    check("probeFields", () -> names(scene.getNamedNode("Probe").getFieldDefinitions()).contains("translation:19:3"));
    check("unreadable", () -> ((MFNode) scene.getNamedNode("Probe").getField("addChildren")).size());
    check("notWritable", () -> {
      SFBool bound = (SFBool) scene.getNamedNode("V2").getField("isBound");
      if (bound.isWritable()) return "writable";
      bound.setValue(true);
      return "written";
    });
    check("sendable", () -> scene.getNamedNode("Probe").getField("addChildren").isWritable());
    check("insideInline", () -> scene.getNamedNode("Inner::Box"));
    check("selfFields", () -> names(self.getFieldDefinitions()).contains("set_in:19:1"));
    check("protos", () -> String.join(",", scene.getProtosNames()));
    check("protoFields", () -> names(scene.getProtoDeclaration("Thing").getFieldDefinitions()));
    check("prototypeCollision", () -> {
      X3DNode relay = scene.getNamedNode("Relay");
      long namesakes = Arrays.stream(relay.getFieldDefinitions())
          .filter(f -> f.getName().equals("translation")).count();
      float[] color = new float[3];
      SFColor field = (SFColor) relay.getField("translation");
      field.getValue(color);
      field.setValue(new float[] {1, 0, 0});
      return namesakes + "|" + color[1];
    });
    check("externs", () -> String.join(",", scene.getExternProtoNames()));
    check("externState", () -> scene.getExternProtoDeclaration("Far").getLoadState());
    check("externUrl", () -> scene.getExternProtoDeclaration("Far").getURLs()[0]);
    check("createProto", () -> {
      X3DNode made = scene.createProto("Thing");
      String was = made.getNodeName() + " " + ((SFFloat) made.getField("size")).getValue();
      scene.addRootNode(made);
      SFColor color = (SFColor) made.getField("translation");
      float[] v = new float[3];
      color.getValue(v);
      scene.removeRootNode(made);
      return was + " " + v[1];
    });
    check("editProtos", () -> {
      X3DScene lib = browser.createX3DFromString("PROTO Made [ inputOutput SFInt32 n 7 ] { Group { } }");
      X3DProtoDeclaration p = lib.getProtoDeclaration("Made");
      scene.updateProtoDeclaration("Made", p);
      scene.updateProtoDeclaration("Other", p);
      String was = String.join(",", scene.getProtosNames());
      scene.removeProtoDeclaration("Other");
      return was + " " + lib.getProtosNames()[0] + " " + ((SFInt32) p.createInstance().getField("n")).getValue() + " "
          + String.join(",", scene.getProtosNames());
    });
    check("exports", () -> String.join(",", scene.getExportedNodes()));
    check("exported", () -> scene.getExportedNode("P").getNodeName());
    check("updateExport", () -> {
      scene.updateExportedNode("Source", "S2");
      String all = String.join(",", scene.getExportedNodes());
      scene.removeExportedNode("S2");
      return all + "|" + String.join(",", scene.getExportedNodes());
    });
    check("alias", () -> {
      scene.updateNamedNode("Alias", scene.getNamedNode("Probe"));
      float[] t = new float[3];
      ((SFVec3f) scene.getNamedNode("Alias").getField("translation")).getValue(t);
      scene.removeNamedNode("Alias");
      return t[0];
    });
    check("aliasGone", () -> scene.getNamedNode("Alias"));
    check("meta", () -> {
      scene.addMetaData("k", "v");
      String v = scene.getMetaData().get("k");
      scene.removeMetaData("k");
      return v + "|" + scene.getMetaData().containsKey("k");
    });
    check("imported", () -> scene.getImportedNode("Imp").getNodeName());
    check("importUpdate", () -> {
      scene.updateImportedNode("Out", "Mine", scene.getNamedNode("Inl"));
      String type = scene.getImportedNode("Mine").getNodeName();
      scene.removeImportedNode("Mine");
      return type;
    });
    check("fromString", () -> {
      X3DScene made = browser.createX3DFromString("<Transform DEF='T'><Group DEF='In'/></Transform>");
      X3DNode t = made.getRootNodes()[0];
      scene.addRootNode(t);
      return t.getNodeName() + "|" + made.getEncoding() + "|" + String.join(",", made.getNamedNodes()) + "|"
          + made.getNamedNode("In").getNodeName();
    });
    check("fromStringNames", () -> {
      X3DScene made = browser.createX3DFromString("<Group DEF='G'/><Inline DEF='I' load='false'/><EXPORT localDEF='G' AS='E'/>"
          + "<IMPORT inlineDEF='I' importedDEF='Out' AS='Late'/>");
      String late = "loaded";
      try {
        made.getImportedNode("Late");
      } catch (InvalidNodeException e) {
        late = "waiting";
      }
      made.updateImportedNode("Out", "Now", scene.getNamedNode("Inl"));
      return made.getExportedNode("E").getNodeName() + "|" + String.join(",", made.getExportedNodes()) + "|" + late + "|"
          + made.getImportedNode("Now").getNodeName();
    });
    check("fromStream", () -> browser.createX3DFromStream("",
        new ByteArrayInputStream("Group {}".getBytes(StandardCharsets.UTF_8))).getRootNodes()[0].getNodeName());
    check("fromStreamCapabilities", () -> {
      String tooHigh = "<X3D version='4.0' profile='Core'><head><component name='Sound' level='4'/>"
          + "</head><Scene><WorldInfo/></Scene></X3D>";
      try {
        browser.createX3DFromStream("", new ByteArrayInputStream(tooHigh.getBytes(StandardCharsets.UTF_8)));
        return "accepted";
      } catch (RuntimeException rejected) {
        return Boolean.toString(rejected.getMessage().contains("Sound:4"));
      }
    });
    check("importDocument", () -> {
      org.w3c.dom.Document d = DocumentBuilderFactory.newInstance().newDocumentBuilder().newDocument();
      d.appendChild(d.createElement("Shape"));
      return browser.importDocument(d.getDocumentElement()).getRootNodes()[0].getNodeName();
    });
    check("fromUrlSync", () -> browser.createX3DFromURL(new String[] {"x.x3d"}));
    check("createNode", () -> scene.createNode("Group").getNodeName());
    check("createScene", () -> {
      X3DScene s = browser.createScene(browser.getProfile("Interchange"), new ComponentInfo[0]);
      X3DNode g = s.createNode("Group");
      s.addRootNode(g);
      s.updateNamedNode("G", g);
      s.updateExportedNode("G", "E");
      return s.getProfile().getName() + "|" + s.getRootNodes().length + "|" + s.getExportedNode("E").getNodeName();
    });
    check("redundantRoutes", () -> {
      X3DScene detached = browser.createScene(browser.getProfile("Interchange"), new ComponentInfo[0]);
      X3DNode source = detached.createNode("Transform");
      X3DNode left = detached.createNode("Transform");
      X3DNode right = detached.createNode("Transform");
      X3DRoute first = detached.addRoute(source, "translation", left, "translation");
      X3DRoute alias = detached.addRoute(source, "translation_changed", left, "set_translation");
      if (first != alias) throw new AssertionError("a duplicate route returned a different route");
      detached.addRoute(source, "translation", right, "translation");
      int before = detached.getRoutes().length;
      detached.removeRoute(alias);
      int after = detached.getRoutes().length;
      detached.addRoute(source, "translation_changed", left, "set_translation");
      return before + "|" + after + "|" + detached.getRoutes().length;
    });
    check("selfRouteAliases", () -> {
      X3DScene detached = browser.createScene(browser.getProfile("Interchange"), new ComponentInfo[0]);
      int liveBefore = scene.getRoutes().length;
      detached.addRoute(self, "m", self, "m");
      X3DNode named = scene.getNamedNode("B");
      detached.addRoute(named, "m_changed", named, "set_m");
      X3DRoute alias = scene.addRoute(named, "m_changed", named, "set_m");
      int before = detached.getRoutes().length;
      int liveAdded = scene.getRoutes().length - liveBefore;
      detached.removeRoute(alias);
      return before + "|" + detached.getRoutes().length + "|" + liveAdded
          + "|" + (scene.getRoutes().length - liveBefore);
    });
    check("image", () -> {
      SFImage img = (SFImage) scene.getNamedNode("Pix").getField("image");
      int[] px = new int[img.getWidth() * img.getHeight()];
      img.getPixels(px);
      BufferedImage b = (BufferedImage) img.getImage();
      String seen = img.getWidth() + "x" + img.getHeight() + "x" + img.getComponents() + "|"
          + Integer.toHexString(px[1]) + "|" + Integer.toHexString(b.getRGB(1, 0));
      BufferedImage two = new BufferedImage(1, 2, BufferedImage.TYPE_INT_ARGB);
      two.setRGB(0, 0, 0xFF0000FF); // top row: blue
      two.setRGB(0, 1, 0xFFFFFFFF);
      img.setImage(two);
      return seen;
    });
    check("matrix", () -> {
      ((SFMatrix3f) fields.get("m")).setValue(new float[] {2, 0, 0, 0, 2, 0, 0, 0, 2});
      return fields.get("m").getDefinition().getFieldType();
    });
    check("vec4s", () -> {
      MFVec4f v = (MFVec4f) fields.get("quads");
      v.append(new float[] {1, 2, 3, 4});
      v.append(new float[] {5, 6, 7, 8});
      return v.size();
    });
    check("images", () -> {
      MFImage m = (MFImage) fields.get("pics");
      m.setValue(9, new int[] {1, 1, 1, 0x7F, 2, 1, 2, 0x1234, 0x5678});
      m.removeValue(8);
      return "!" + m.size();
    });
    check("imagesFlat", () -> {
      MFImage m = (MFImage) fields.get("pics");
      int[] flat = new int[m.flatSize()];
      m.getValue(flat);
      return m.size() + "|" + flat.length + "|" + m.getWidth(1);
    });
    check("nodeType", () -> scene.getNamedNode("Probe").getNodeType());
    check("metadata", () -> scene.getNamedNode("Probe").getMetadata());
    check("disposed", () -> {
      X3DNode p = scene.getNamedNode("Probe");
      p.dispose();
      return p.getField("translation");
    });
    check("missingLayer", () -> {
      browser.nextViewpoint(9);
      return "ok";
    });
    check("nextViewpoint", () -> {
      browser.nextViewpoint();
      return "ok";
    });
    StringBuilder out = new StringBuilder();
    for (Map.Entry<String, String> e : report.entrySet()) out.append(e.getKey()).append('=').append(e.getValue()).append(';');
    this.<SFString>field("report").setValue(out.toString());
  }
}
