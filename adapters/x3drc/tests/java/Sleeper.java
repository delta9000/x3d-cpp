import java.util.Map;
import x3drc.script.Browser;
import x3drc.script.Field;
import x3drc.script.X3DScriptImplementation;

/** A handler that never returns in time. */
public class Sleeper implements X3DScriptImplementation {
  public void setBrowser(Browser b) {}

  public void setFields(Field self, Map<String, Field> f) {
    f.get("set_in").addListener((field, value, time) -> {
      try {
        Thread.sleep(30_000);
      } catch (InterruptedException e) {
        Thread.currentThread().interrupt();
      }
    });
  }
}
