package org.web3d.x3d.sai;

/**
 * A Script program. The class must be public with a public constructor that takes no arguments.
 * The host makes one instance per Script node, and calls setBrowser, setFields and initialize
 * once, in that order. Events then reach the listeners the program added to its fields.
 */
public interface X3DScriptImplementation {
  /**
   * Gives the program the browser. Keep it in a field.
   *
   * @param browser the browser
   */
  void setBrowser(Browser browser);

  /**
   * Gives the program its Script node. Keep both arguments in fields.
   *
   * @param externalView the Script node, for passing it on or reading url and directOutput
   * @param fields the fields the scene declares on the Script, by name; a name it does not
   *     declare gives null
   */
  void setFields(X3DScriptNode externalView, java.util.Map<String, X3DField> fields);

  /** Called once, before the first event. Add listeners to the inputs here. */
  void initialize();

  /** Called after the events of a cascade were delivered; writes here join the same cascade. */
  void eventsProcessed();

  /** Called when the Script leaves the scene or its url changes. */
  void shutdown();
}
