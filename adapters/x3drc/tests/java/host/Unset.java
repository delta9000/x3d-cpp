import org.web3d.x3d.sai.*;

/**
 * Reports what a Script reads from outputs it has not sent yet, from an index past an MF
 * field's end, from System.in, and whether its own node arrives as the one setFields gave.
 */
public class Unset extends Base {
  public void initialize() {
    float[] v = {9, 9, 9};
    this.<SFVec3f>field("vector").getValue(v);
    SFInt32 count = field("count");
    count.setValue(count.getValue() + 1);
    String past;
    try {
      this.<MFInt32>field("list").get1Value(0);
      past = "ok";
    } catch (ArrayIndexOutOfBoundsException e) {
      past = "refused";
    }
    int in;
    try {
      in = System.in.read();
    } catch (java.io.IOException e) {
      in = -2;
    }
    SFNode me = field("me");
    this.<SFString>field("report").setValue(v[0] + "," + v[1] + "," + v[2] + " " + count.getValue()
        + " " + past + " " + in + " " + (me.getValue() == self) + " " + (me.getValue() == me.getValue()));
  }
}
