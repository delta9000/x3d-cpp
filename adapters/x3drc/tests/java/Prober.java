import java.util.List;
import java.util.Map;
import x3drc.script.Browser;
import x3drc.script.Field;
import x3drc.script.SaiException;
import x3drc.script.X3DScriptImplementation;

/**
 * On set_in: reads Probe.translation back from the runtime (a nested call), emits it as out,
 * then tries a write to another node and a dynamic ROUTE, reporting how each went.
 */
public class Prober implements X3DScriptImplementation {
  private Browser browser;

  public void setBrowser(Browser b) { browser = b; }

  public void setFields(Field self, Map<String, Field> f) {
    f.get("set_in").addListener((field, value, time) -> {
      List<?> seen = (List<?>) browser.getField("Probe", "translation");
      f.get("out").setValue(seen);
      f.get("writeStatus").setValue(attempt(() ->
          browser.setField("Target", "translation", new double[] {7, 8, 9})));
      f.get("routeStatus").setValue(attempt(() ->
          browser.addRoute("Probe", "translation_changed", "Follower", "set_translation")));
      f.get("missingStatus").setValue(attempt(() -> browser.getField("NoSuchNode", "translation")));
      browser.print("probed at " + time);
    });
  }

  private static String attempt(Runnable r) {
    try {
      r.run();
      return "ok";
    } catch (SaiException e) {
      return e.kind;
    }
  }
}
