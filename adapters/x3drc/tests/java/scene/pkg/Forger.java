package pkg;

import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.util.LinkedHashMap;
import java.util.Map;
import org.web3d.x3d.sai.*;

/**
 * Reaches past the SAI with reflection to send nested requests the runtime never invited: on
 * set_in (x, y) it reads translation through node handle n-x-y, which it was never given, and
 * asks sai.loadClass for each path in `paths`. `status` gets one word per attempt.
 */
public class Forger implements X3DScriptImplementation {
  private X3DScriptNode self;
  private Map<String, X3DField> fields;

  public void setBrowser(Browser b) {}

  public void setFields(X3DScriptNode s, Map<String, X3DField> f) {
    self = s;
    fields = f;
  }

  public void initialize() {
    fields.get("set_in").addX3DEventListener(e -> {
      StringBuilder status = new StringBuilder();
      try {
        Object instance = instance();
        Method nodeRef = instance.getClass().getDeclaredMethod("nodeRef", String.class, String.class);
        nodeRef.setAccessible(true);
        Method sai = instance.getClass().getDeclaredMethod("sai", String.class, Map.class);
        sai.setAccessible(true);
        float[] in = new float[3];
        ((SFVec3f) e.getSource()).getValue(in);
        String handle = "n-" + (int) in[0] + "-" + (int) in[1];
        status.append(attempt(() -> {
          X3DNode n = (X3DNode) nodeRef.invoke(instance, handle, null);
          float[] v = new float[3];
          ((SFVec3f) n.getField("translation")).getValue(v);
          return "read" + v[0];
        }));
        for (String path : ((SFString) fields.get("paths")).getValue().split(" ")) {
          status.append(' ').append(attempt(() -> {
            sai.invoke(instance, "sai.loadClass", new LinkedHashMap<String, Object>(Map.of("path", path)));
            return "loaded";
          }));
        }
      } catch (ReflectiveOperationException x) {
        status.append("reflection ").append(x);
      }
      ((SFString) fields.get("status")).setValue(status.toString());
    });
  }

  interface Attempt {
    String run() throws Exception;
  }

  private static String attempt(Attempt a) {
    try {
      return a.run();
    } catch (java.lang.reflect.InvocationTargetException x) {
      return x.getCause().getClass().getSimpleName();
    } catch (X3DException x) {
      return x.getClass().getSimpleName();
    } catch (Exception x) {
      return x.getClass().getSimpleName();
    }
  }

  /** The host's Instance that owns `self` (the enclosing object of its NodeRef). */
  private Object instance() throws ReflectiveOperationException {
    for (Field f : self.getClass().getDeclaredFields()) {
      if (f.getName().startsWith("this$")) {
        f.setAccessible(true);
        return f.get(self);
      }
    }
    throw new NoSuchFieldException("enclosing instance");
  }

  public void eventsProcessed() {}

  public void shutdown() {}
}
