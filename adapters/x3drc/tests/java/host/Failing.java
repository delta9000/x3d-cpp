import org.web3d.x3d.sai.*;

/** Throws from initialize in the way its mode field names, for the messages the host makes. */
public class Failing extends Base {
  static class Broken extends RuntimeException {
    private static final long serialVersionUID = 1;

    @Override public String getMessage() { throw new IllegalStateException("no message"); }

    @Override public synchronized Throwable getCause() { throw new IllegalStateException("no cause"); }
  }

  @Override public void initialize() {
    switch (this.<SFString>field("mode").getValue()) {
      case "cause": cause(); break;
      case "cast": ((SFVec3d) fields.get("out")).setValue(new double[3]); break;
      default: throw new Broken();
    }
  }

  private static void cause() {
    try {
      System.out.println(1 / (Failing.class.getName().length() - 7));
    } catch (ArithmeticException e) {
      throw new IllegalStateException("outer", e);
    }
  }
}
