package org.web3d.x3d.sai;

import java.io.InputStream;
import java.util.Map;

/**
 * The browser as a Script sees it: the way to the running scene, to new nodes and to the log.
 * Like every SAI call, its methods work only while the Script handles an event.
 */
public interface Browser {
  /** {@return the browser's name, as the host application gave it} */
  String getName();

  /** {@return the browser's version, as the host application gave it} */
  String getVersion();

  /** {@return the X3D profiles, each with its components} */
  ProfileInfo[] getSupportedProfiles();

  /**
   * Finds a profile.
   *
   * @param name the profile's name, such as "Immersive"
   * @return the profile
   * @throws NotSupportedException if there is no such profile
   */
  ProfileInfo getProfile(String name);

  /** {@return every component, at the highest level a profile holds it} */
  ComponentInfo[] getSupportedComponents();

  /**
   * Finds a component.
   *
   * @param name the component's name, such as "Rendering"
   * @param level the level wanted
   * @return the component at that level
   * @throws NotSupportedException if the browser lacks the component or the level
   */
  ComponentInfo getComponentInfo(String name, int level);

  /** {@return the running scene; it is also an {@link X3DScene}, so it may be cast to one} */
  X3DExecutionContext getExecutionContext();

  /**
   * An empty scene, held by the Script until replaceWorld.
   *
   * @param profile the scene's profile, or null
   * @param components components beyond the profile, or null
   * @return the scene
   */
  X3DScene createScene(ProfileInfo profile, ComponentInfo[] components);

  /** {@return the speed of the bound viewpoint over the last tick, in metres per second} */
  float getCurrentSpeed();

  /** {@return the frame rate: 1 / the time between the last two ticks} */
  float getCurrentFrameRate();

  /**
   * Replaces the world with the scene's root nodes once the cascade finishes.
   *
   * @param scene the scene to show
   */
  void replaceWorld(X3DScene scene);

  /**
   * Asks the host application to open a url, as an Anchor does.
   *
   * @param url the urls, in order of preference
   * @param parameters passed on as "key=value" strings, as the Anchor parameter field holds them;
   *     may be null
   */
  void loadURL(String[] url, Map<String, Object> parameters);

  /** {@return the description of the running world, or an empty string} */
  String getDescription();

  /**
   * Describes the running world. The host application and every Script read the same text.
   *
   * @param desc the description
   */
  void setDescription(String desc);

  /**
   * Parses a scene from text in any encoding the runtime reads. The nodes join the running scene
   * when the Script puts them there, for example with addRootNode.
   *
   * @param x3dString the scene, with its profile, such as
   *     {@code <X3D profile='Immersive' version='4.0'><Scene>...</Scene></X3D>}
   * @return the scene's root nodes, DEF names and PROTO declarations
   * @throws X3DException if the text is not a scene or declares no profile; the message says why and
   *     where
   */
  X3DScene createX3DFromString(String x3dString);

  /**
   * Parses a scene from a stream of UTF-8 text, as createX3DFromString does.
   *
   * @param fileParent not used: urls in the text are not fetched while it is read
   * @param is the stream, at most 64 MiB; the caller closes it
   * @return the scene
   * @throws InvalidURLException if the stream cannot be read
   * @throws X3DException if the text is not a scene, as for createX3DFromString
   */
  X3DScene createX3DFromStream(String fileParent, InputStream is);

  /**
   * Not provided: the runtime never blocks a cascade on a fetch. Use the three-argument form.
   *
   * @param url the urls
   * @return nothing
   * @throws NotSupportedException always
   */
  X3DScene createX3DFromURL(String[] url);

  /**
   * Fetches the url through the runtime and sends its root nodes to a field on a later tick.
   *
   * @param url the urls, in order of preference
   * @param node the node that receives the root nodes; one other than the Script needs
   *     directOutput TRUE
   * @param event its MFNode field, inputOnly or inputOutput
   */
  void createX3DFromURL(String[] url, X3DNode node, String event);

  /**
   * Builds a scene from an XML DOM node, as createX3DFromString does from text.
   *
   * @param element the X3D document or its X3D element
   * @return the scene
   */
  X3DScene importDocument(org.w3c.dom.Node element);

  /**
   * Writes to the Script's log.
   *
   * @param msg written as String.valueOf gives it
   */
  void print(Object msg);

  /**
   * Writes a line to the Script's log.
   *
   * @param msg written as String.valueOf gives it
   */
  void println(Object msg);

  /** Binds the viewpoint after the bound one in the navigation layer. */
  void nextViewpoint();

  /**
   * Binds the viewpoint after the bound one in a layer.
   *
   * @param layer the layer's id
   * @throws InvalidOperationTimingException if there is no such layer
   */
  void nextViewpoint(int layer);

  /** Binds the viewpoint before the bound one in the navigation layer. */
  void previousViewpoint();

  /**
   * Binds the viewpoint before the bound one in a layer.
   *
   * @param layer the layer's id
   * @throws InvalidOperationTimingException if there is no such layer
   */
  void previousViewpoint(int layer);

  /** Binds the first viewpoint in the navigation layer. */
  void firstViewpoint();

  /**
   * Binds the first viewpoint in a layer.
   *
   * @param layer the layer's id
   * @throws InvalidOperationTimingException if there is no such layer
   */
  void firstViewpoint(int layer);

  /** Binds the last viewpoint in the navigation layer. */
  void lastViewpoint();

  /**
   * Binds the last viewpoint in a layer.
   *
   * @param layer the layer's id
   * @throws InvalidOperationTimingException if there is no such layer
   */
  void lastViewpoint(int layer);

  /**
   * {@return the rendering properties of ISO/IEC 19775-2, by name; empty when the host application
   * reports none}
   */
  Map<String, Object> getRenderingProperties();

  /** {@return the browser properties of ISO/IEC 19775-2, by name} */
  Map<String, Object> getBrowserProperties();
}
