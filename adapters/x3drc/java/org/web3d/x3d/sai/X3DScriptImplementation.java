package org.web3d.x3d.sai;

/** A Script program. The host calls setBrowser, setFields, then initialize. */
public interface X3DScriptImplementation {
  void setBrowser(Browser browser);

  void setFields(X3DScriptNode externalView, java.util.Map<String, X3DField> fields);

  void initialize();

  void eventsProcessed();

  void shutdown();
}
