package x3drc.script;

import java.util.Map;

/**
 * A Script program, shaped after X3DScriptImplementation in ISO/IEC 19777-2. The host calls
 * setBrowser and setFields after construction, then initialize, then delivers events to the
 * listeners the program put on its input fields.
 */
public interface X3DScriptImplementation {
  void setBrowser(Browser browser);

  void setFields(Field self, Map<String, Field> fields);

  default void initialize() {}

  default void prepareEvents() {}

  default void eventsProcessed() {}

  default void shutdown() {}
}
