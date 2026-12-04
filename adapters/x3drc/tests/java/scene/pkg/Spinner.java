package pkg;

import java.util.Map;
import org.web3d.x3d.sai.*;
import util.Vec;

/**
 * Loaded from a .class url, so the host has never seen it: util.Vec and the inner class Scale
 * come through the runtime's resolver (sai.loadClass). out = in * frames seen so far.
 */
public class Spinner implements X3DPerFrameObserverScript {
  private Map<String, X3DField> fields;
  private int frames;

  public void setBrowser(Browser b) {}

  public void setFields(X3DScriptNode self, Map<String, X3DField> f) { fields = f; }

  public void initialize() {
    fields.get("set_in").addX3DEventListener(e -> {
      float[] v = new float[3];
      ((SFVec3f) e.getSource()).getValue(v);
      ((SFVec3f) fields.get("out")).setValue(new Scale().apply(v));
    });
  }

  public void prepareEvents() { frames++; }

  public void eventsProcessed() {}

  public void shutdown() {}

  private final class Scale {
    float[] apply(float[] v) { return Vec.scale(v, frames); }
  }
}
