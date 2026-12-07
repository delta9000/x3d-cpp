import org.web3d.x3d.sai.*;

/**
 * Listens to Probe.translation from initialize: each event it gets is copied to out and
 * counted in seen. set_stop removes the listener.
 */
public class Watcher extends Base {
  private final X3DFieldEventListener copy = e -> {
    float[] v = new float[3];
    ((SFVec3f) e.getSource()).getValue(v);
    this.<SFVec3f>field("out").setValue(v);
    SFInt32 seen = field("seen");
    seen.setValue(seen.getValue() + 1);
  };
  private X3DField watched;

  public void initialize() {
    watched = browser.getExecutionContext().getNamedNode("Probe").getField("translation");
    watched.addX3DEventListener(copy);
    on("set_stop", e -> watched.removeX3DEventListener(copy));
  }
}
