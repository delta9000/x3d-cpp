package x3drc.script;

/** Receives the events delivered to one input field, with the event's timestamp. */
@FunctionalInterface
public interface FieldListener {
  void event(Field field, Object value, double time);
}
