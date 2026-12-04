import org.web3d.x3d.sai.*;

/** Sleeps sleepMs when in.x is 1; out = (time, 0, 0). inits counts initializations. */
public class Sleeper extends Base {
  public void initialize() {
    this.<SFInt32>field("inits").setValue(1);
    int ms = this.<SFInt32>field("sleepMs").getValue();
    on("set_in", e -> {
      float[] v = new float[3];
      ((SFVec3f) e.getSource()).getValue(v);
      if (v[0] == 1) try {
        Thread.sleep(ms);
      } catch (InterruptedException x) {
        Thread.currentThread().interrupt();
      }
      this.<SFVec3f>field("out").setValue(new float[] {(float) e.getTime(), 0, 0});
    });
  }
}
