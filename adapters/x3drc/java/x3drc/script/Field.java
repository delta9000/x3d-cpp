package x3drc.script;

import java.util.ArrayList;
import java.util.List;

/**
 * One author field of the Script. Values are wire values: Double, Boolean, String, or a
 * List of Double for vectors and MF fields. setValue on an output queues an event at the
 * timestamp of the call being served; the runtime posts it when the host replies.
 */
public final class Field {
  public final String name, type, access;
  private Object value;
  private final List<FieldListener> listeners = new ArrayList<>();
  private final ScriptHost.Instance owner;

  Field(ScriptHost.Instance owner, String name, String type, String access, Object value) {
    this.owner = owner;
    this.name = name;
    this.type = type;
    this.access = access;
    this.value = value;
  }

  public Object getValue() { return value; }

  public double getDouble() { return ((Number) value).doubleValue(); }

  public boolean getBoolean() { return (Boolean) value; }

  public double[] getDoubles() { return ScriptHost.doubles(value); }

  public void setValue(Object v) {
    value = ScriptHost.normalize(v);
    owner.output(name, value);
  }

  public void addListener(FieldListener l) { listeners.add(l); }

  void deliver(Object v, double time) {
    value = v;
    for (FieldListener l : listeners) l.event(this, v, time);
  }

  void update(Object v) { value = v; }
}
