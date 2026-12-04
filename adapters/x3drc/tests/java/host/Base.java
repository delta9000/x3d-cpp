import java.util.Map;
import org.web3d.x3d.sai.*;

/** Common plumbing for the test Scripts: keeps the browser and fields. */
public abstract class Base implements X3DScriptImplementation {
  protected Browser browser;
  protected X3DScriptNode self;
  protected Map<String, X3DField> fields;

  public void setBrowser(Browser b) { browser = b; }

  public void setFields(X3DScriptNode self, Map<String, X3DField> f) {
    this.self = self;
    this.fields = f;
  }

  @SuppressWarnings("unchecked")
  protected <T extends X3DField> T field(String name) { return (T) fields.get(name); }

  protected void on(String name, X3DFieldEventListener l) { fields.get(name).addX3DEventListener(l); }

  public void initialize() {}

  public void eventsProcessed() {}

  public void shutdown() {}
}
