import java.util.Map;
import x3drc.script.Browser;
import x3drc.script.Field;
import x3drc.script.X3DScriptImplementation;

/** out = 2 * in; stamp = the event's timestamp. */
public class Doubler implements X3DScriptImplementation {
  public void setBrowser(Browser b) {}

  public void setFields(Field self, Map<String, Field> f) {
    f.get("set_in").addListener((field, value, time) -> {
      double[] v = field.getDoubles();
      f.get("out").setValue(new double[] {2 * v[0], 2 * v[1], 2 * v[2]});
      f.get("stamp").setValue(time);
    });
  }
}
