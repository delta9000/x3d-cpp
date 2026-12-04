import org.web3d.x3d.sai.*;

/** Its shutdown() writes bye = TRUE: an event of the url change's timestamp. */
public class Retiring extends Base {
  public void shutdown() { this.<SFBool>field("bye").setValue(true); }
}
