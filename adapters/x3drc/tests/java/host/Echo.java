import org.web3d.x3d.sai.*;

/** out = in; with reads > 0, also reads Probe.translation that many times per event. */
public class Echo extends Base {
  public void initialize() {
    int reads = this.<SFInt32>field("reads").getValue();
    X3DNode probe = reads > 0 ? browser.getExecutionContext().getNamedNode("Probe") : null;
    float[] v = new float[3];
    on("set_in", e -> {
      for (int k = 0; k < reads; k++) ((SFVec3f) probe.getField("translation")).getValue(v);
      ((SFVec3f) e.getSource()).getValue(v);
      this.<SFVec3f>field("out").setValue(v);
    });
  }
}
