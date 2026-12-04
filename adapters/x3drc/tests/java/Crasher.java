import java.util.Map;
import x3drc.script.Browser;
import x3drc.script.Field;
import x3drc.script.X3DScriptImplementation;

/** A handler that takes the whole JVM down mid-event. */
public class Crasher implements X3DScriptImplementation {
  public void setBrowser(Browser b) {}

  public void setFields(Field self, Map<String, Field> f) {
    f.get("set_in").addListener((field, value, time) -> Runtime.getRuntime().halt(3));
  }
}
