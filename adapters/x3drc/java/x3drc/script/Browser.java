package x3drc.script;

/**
 * The runtime as seen from a Script: each call but getCurrentTime is a nested sai.* request
 * answered by the runtime while it waits on this Script, so it sees the cascade as it is.
 * Node addresses are X3DRC addresses (a DEF name, "Inline::Name") or "$self".
 */
public interface Browser {
  double getCurrentTime();

  void print(String message);

  Object getField(String node, String field);

  void setField(String node, String field, Object value);

  void addRoute(String fromNode, String fromField, String toNode, String toField);

  void deleteRoute(String fromNode, String fromField, String toNode, String toField);
}
