import java.util.Map;
import org.web3d.x3d.sai.Browser;
import org.web3d.x3d.sai.SFVec3f;
import org.web3d.x3d.sai.X3DField;
import org.web3d.x3d.sai.X3DFieldEvent;
import org.web3d.x3d.sai.X3DFieldEventListener;
import org.web3d.x3d.sai.X3DScriptImplementation;
import org.web3d.x3d.sai.X3DScriptNode;

/** A plain ISO/IEC 19777-2 Script: every set_fraction event sets out to (1, 0, 0). */
public class Bump implements X3DScriptImplementation, X3DFieldEventListener {
  private Map<String, X3DField> fields;

  public void setBrowser(Browser browser) {}

  public void setFields(X3DScriptNode self, Map<String, X3DField> fields) {
    this.fields = fields;
  }

  public void initialize() {
    fields.get("set_fraction").addX3DEventListener(this);
  }

  public void readableFieldChanged(X3DFieldEvent event) {
    ((SFVec3f) fields.get("out")).setValue(new float[] {1, 0, 0});
  }

  public void eventsProcessed() {}

  public void shutdown() {}
}
