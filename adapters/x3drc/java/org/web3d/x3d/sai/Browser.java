package org.web3d.x3d.sai;

/** The browser as a Script sees it. A subset: no scene creation, loadURL or replaceWorld. */
public interface Browser {
  String getName();

  String getVersion();

  float getCurrentSpeed();

  float getCurrentFrameRate();

  String getDescription();

  void setDescription(String desc);

  X3DExecutionContext getExecutionContext();

  void print(Object msg);

  void println(Object msg);
}
