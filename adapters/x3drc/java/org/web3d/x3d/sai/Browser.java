package org.web3d.x3d.sai;

import java.io.InputStream;
import java.util.Map;

/** The browser as a Script sees it. */
public interface Browser {
  String getName();

  String getVersion();

  ProfileInfo[] getSupportedProfiles();

  ProfileInfo getProfile(String name);

  ComponentInfo[] getSupportedComponents();

  ComponentInfo getComponentInfo(String name, int level);

  X3DExecutionContext getExecutionContext();

  /** An empty scene, held by the Script until replaceWorld. */
  X3DScene createScene(ProfileInfo profile, ComponentInfo[] components);

  float getCurrentSpeed();

  float getCurrentFrameRate();

  /** Replaces the world with the scene's root nodes once the cascade finishes. */
  void replaceWorld(X3DScene scene);

  /** Parameters become "key=value" strings, as the Anchor parameter field holds them. */
  void loadURL(String[] url, Map<String, Object> parameters);

  String getDescription();

  void setDescription(String desc);

  X3DScene createX3DFromString(String x3dString);

  X3DScene createX3DFromStream(String fileParent, InputStream is);

  /** Not provided: the runtime never blocks a cascade on a fetch. Use the three-argument form. */
  X3DScene createX3DFromURL(String[] url);

  /** Fetches the url through the runtime and sends its root nodes to the MFNode input. */
  void createX3DFromURL(String[] url, X3DNode node, String event);

  X3DScene importDocument(org.w3c.dom.Node element);

  void print(Object msg);

  void println(Object msg);

  void nextViewpoint();

  void nextViewpoint(int layer);

  void previousViewpoint();

  void previousViewpoint(int layer);

  void firstViewpoint();

  void firstViewpoint(int layer);

  void lastViewpoint();

  void lastViewpoint(int layer);

  /** Empty: the runtime does not render. */
  Map<String, Object> getRenderingProperties();

  Map<String, Object> getBrowserProperties();
}
