import org.web3d.x3d.sai.*;

/** out = 2 * in; stamp = the event's timestamp. */
public class Doubler extends Base {
  public void initialize() {
    on("set_in", e -> {
      float[] v = new float[3];
      ((SFVec3f) e.getSource()).getValue(v);
      this.<SFVec3f>field("out").setValue(new float[] {2 * v[0], 2 * v[1], 2 * v[2]});
      this.<SFTime>field("stamp").setValue(e.getTime());
    });
  }
}
