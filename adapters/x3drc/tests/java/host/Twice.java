import org.web3d.x3d.sai.*;

/** Writes out twice and reads its own output back in between. */
public class Twice extends Base {
  public void initialize() {
    on("set_in", e -> {
      SFVec3f out = field("out");
      out.setValue(new float[] {1, 0, 0});
      float[] back = new float[3];
      out.getValue(back);
      out.setValue(new float[] {back[0] + 1, 0, 0});
      this.<SFFloat>field("bad").setValue(Float.NaN);
    });
  }

  public void eventsProcessed() {
    this.<SFVec3f>field("out").setValue(new float[] {3, 0, 0});
  }
}
