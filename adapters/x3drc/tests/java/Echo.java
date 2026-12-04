import java.util.Map;
import x3drc.script.Browser;
import x3drc.script.Field;
import x3drc.script.X3DScriptImplementation;

/** out = in; with reads > 0, also reads Probe.translation that many times per event. */
public class Echo implements X3DScriptImplementation {
  private Browser browser;

  public void setBrowser(Browser b) { browser = b; }

  public void setFields(Field self, Map<String, Field> f) {
    int reads = (int) f.get("reads").getDouble();
    f.get("set_in").addListener((field, value, time) -> {
      for (int k = 0; k < reads; k++) browser.getField("Probe", "translation");
      f.get("out").setValue(value);
    });
  }
}
