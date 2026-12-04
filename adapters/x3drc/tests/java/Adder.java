import java.util.Map;
import x3drc.script.Browser;
import x3drc.script.Field;
import x3drc.script.X3DScriptImplementation;

/** out = in + (1, 0, 0); stamp = the event's timestamp; count = events this cascade. */
public class Adder implements X3DScriptImplementation {
  private Map<String, Field> f;
  private int count;

  public void setBrowser(Browser b) {}

  public void setFields(Field self, Map<String, Field> fields) {
    f = fields;
    f.get("set_in").addListener((field, value, time) -> {
      double[] v = field.getDoubles();
      f.get("out").setValue(new double[] {v[0] + 1, v[1], v[2]});
      f.get("stamp").setValue(time);
      count++;
    });
  }

  public void eventsProcessed() {
    f.get("count").setValue(count);
    count = 0;
  }
}
