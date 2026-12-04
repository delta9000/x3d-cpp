import org.web3d.x3d.sai.*;

/** out = in + (1, 0, 0); stamp = the event's timestamp; count = events this cascade. */
public class Adder extends Base {
  private int count;

  public void initialize() {
    on("set_in", e -> {
      float[] v = new float[3];
      ((SFVec3f) e.getSource()).getValue(v);
      v[0] += 1;
      this.<SFVec3f>field("out").setValue(v);
      this.<SFTime>field("stamp").setValue(e.getTime());
      count++;
    });
  }

  public void eventsProcessed() {
    this.<SFInt32>field("count").setValue(count);
    count = 0;
  }
}
