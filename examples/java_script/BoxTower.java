import java.util.Map;
import org.web3d.x3d.sai.*;

/**
 * Builds a tower: every event on {@code grow} adds a box to the {@code tower} node, up to
 * {@code limit} boxes, and sends the new number of boxes out as {@code label}.
 */
public class BoxTower implements X3DScriptImplementation {
  private Browser browser;
  private Map<String, X3DField> fields;
  private int boxes;

  @Override public void setBrowser(Browser browser) { this.browser = browser; }

  @Override public void setFields(X3DScriptNode self, Map<String, X3DField> fields) { this.fields = fields; }

  @Override public void initialize() {
    fields.get("grow").addX3DEventListener(event -> grow(event.getTime()));
  }

  private void grow(double time) {
    int limit = ((SFInt32) fields.get("limit")).getValue();
    if (boxes == limit) return;

    // Writing to any node but the Script itself needs directOutput='true' on the Script. The new
    // nodes are in no scene until the tower's children name them.
    X3DExecutionContext scene = browser.getExecutionContext();
    X3DNode shape = scene.createNode("Shape");
    ((SFNode) shape.getField("geometry")).setValue(scene.createNode("Box"));
    X3DNode place = scene.createNode("Transform");
    ((SFVec3f) place.getField("translation")).setValue(new float[] {0, 2 * boxes, 0});
    ((MFNode) place.getField("children")).append(shape);

    X3DNode tower = ((SFNode) fields.get("tower")).getValue();
    ((MFNode) tower.getField("children")).append(place);

    boxes++;
    ((MFString) fields.get("label")).setValue(1, new String[] {"boxes: " + boxes});
    browser.println("box " + boxes + " at " + time);
  }

  @Override public void eventsProcessed() {}

  @Override public void shutdown() {}
}
