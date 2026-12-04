import org.web3d.x3d.sai.*;

/** Takes the JVM down when in.x is 1; otherwise out = in. inits counts initializations. */
public class Crasher extends Base {
  private int inits;

  public void initialize() {
    this.<SFInt32>field("inits").setValue(++inits);
    on("set_in", e -> {
      float[] v = new float[3];
      ((SFVec3f) e.getSource()).getValue(v);
      if (v[0] == 1) Runtime.getRuntime().halt(3);
      this.<SFVec3f>field("out").setValue(v);
    });
  }
}
