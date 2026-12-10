import org.web3d.x3d.sai.*;

/**
 * On set_in: reads Probe.translation back from the runtime, emits it as out, then tries a
 * write to another node, a dynamic ROUTE, a missing node and granting itself directOutput.
 */
public class Prober extends Base {
  public void initialize() {
    on("set_in", e -> {
      X3DExecutionContext ctx = browser.getExecutionContext();
      X3DNode probe = ctx.getNamedNode("Probe");
      float[] seen = new float[3];
      ((SFVec3f) probe.getField("translation")).getValue(seen);
      this.<SFVec3f>field("out").setValue(seen);
      status("writeStatus", () ->
          ((SFVec3f) ctx.getNamedNode("Target").getField("translation")).setValue(new float[] {7, 8, 9}));
      status("routeStatus", () -> {
        X3DNode follower = ctx.getNamedNode("Follower");
        ctx.addRoute(probe, "translation_changed", follower, "set_translation");
        ctx.addRoute(probe, "translation", follower, "translation");
      });
      status("routeTypeStatus", () ->
          ctx.addRoute(probe, "translation_changed", ctx.getNamedNode("Follower"), "set_rotation"));
      status("missingStatus", () -> ctx.getNamedNode("NoSuchNode"));
      status("escalateStatus", () -> ((SFBool) self.getField("directOutput")).setValue(true));
      browser.println("probed at " + e.getTime() + " in " + browser.getName());
    });
  }

  private void status(String out, Runnable r) {
    String s;
    try {
      r.run();
      s = "ok";
    } catch (X3DException x) {
      s = x.getClass().getSimpleName();
    }
    this.<SFString>field(out).setValue(s);
  }
}
