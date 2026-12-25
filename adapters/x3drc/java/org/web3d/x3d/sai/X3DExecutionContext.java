package org.web3d.x3d.sai;

/**
 * The scene a Script runs in, from {@link Browser#getExecutionContext}. On the running scene,
 * methods that change it need directOutput TRUE on the Script node, else they throw
 * InvalidWritableFieldException. createNode and createProto do not.
 */
public interface X3DExecutionContext {
  /** An encoding: not known from the world url's extension. */
  int NO_SCENE = 0;
  /** An encoding: a scene a Script built. */
  int SCRIPTED_ENCODING = 1;
  /** An encoding: VRML97 (.wrl). */
  int ASCII_ENCODING = 2;
  /** An encoding: ClassicVRML (.x3dv). */
  int VRML_ENCODING = 3;
  /** An encoding: XML (.x3d). */
  int XML_ENCODING = 4;
  /** An encoding: compressed binary (.x3db). */
  int BINARY_ENCODING = 5;
  /** An encoding: MPEG-4 BIFS. */
  int BIFS_ENCODING = 6;
  /** The last number kept for standard encodings. */
  int LAST_STD_ENCODING = 127;
  /** An encoding: JSON, which the Xj3D constants predate. */
  int JSON_ENCODING = 128;

  /** {@return the X3D version of the scene, such as "4.0"} */
  String getSpecificationVersion();

  /** {@return the encoding constant the world url's extension names} */
  int getEncoding();

  /** {@return the profile the scene declares; null for one parsed from text} */
  ProfileInfo getProfile();

  /** {@return the components the scene declares beyond its profile} */
  ComponentInfo[] getComponents();

  /** {@return the world's url; null for a scene a Script built} */
  String getWorldURL();

  /** {@return the scene's ROUTEs; for a scene a Script built, those it added} */
  X3DRoute[] getRoutes();

  /**
   * Adds a ROUTE.
   *
   * @param fromNode the node that sends
   * @param readableField its outputOnly or inputOutput field
   * @param toNode the node that receives
   * @param writableField its inputOnly or inputOutput field
   * @return the ROUTE, for removeRoute
   * @throws InvalidRouteException if the fields have different types
   * @throws InvalidFieldException if a node lacks the field, or the field cannot send or receive
   */
  X3DRoute addRoute(X3DNode fromNode, String readableField, X3DNode toNode, String writableField);

  /**
   * Removes a ROUTE.
   *
   * @param route one from addRoute or getRoutes
   */
  void removeRoute(X3DRoute route);

  /** {@return the names of the scene's PROTO declarations} */
  String[] getProtosNames();

  /**
   * Finds a PROTO declaration.
   *
   * @param name its name
   * @return the declaration
   * @throws InvalidNodeException if the scene has none of that name
   */
  X3DProtoDeclaration getProtoDeclaration(String name);

  /**
   * Gives a name to a PROTO declaration, replacing the one that has it. Instances already made
   * keep the declaration they came from.
   *
   * @param name the name
   * @param proto a declaration from this browser
   */
  void updateProtoDeclaration(String name, X3DProtoDeclaration proto);

  /**
   * Removes a PROTO declaration. Its instances stay.
   *
   * @param name its name
   * @throws InvalidNodeException if the scene has none of that name
   */
  void removeProtoDeclaration(String name);

  /** {@return the names of the scene's EXTERNPROTO declarations} */
  String[] getExternProtoNames();

  /**
   * Finds an EXTERNPROTO declaration.
   *
   * @param name its name
   * @return the declaration
   * @throws InvalidNodeException if the scene has none of that name
   */
  X3DExternProtoDeclaration getExternProtoDeclaration(String name);

  /**
   * Gives a name to an EXTERNPROTO declaration, replacing the one that has it. Instances already
   * made keep the declaration they came from.
   *
   * @param name the name
   * @param externproto a declaration from this browser
   */
  void updateExternProtoDeclaration(String name, X3DExternProtoDeclaration externproto);

  /**
   * Removes an EXTERNPROTO declaration. Its instances stay.
   *
   * @param name its name
   * @throws InvalidNodeException if the scene has none of that name
   */
  void removeExternProtoDeclaration(String name);

  /** {@return the DEF names, sorted} */
  String[] getNamedNodes();

  /**
   * Finds a node by its DEF name.
   *
   * @param name the DEF name
   * @return the node; the same object each time
   * @throws InvalidNodeException if no node has that name; for a node inside an Inline, use
   *     getImportedNode
   */
  X3DNode getNamedNode(String name);

  /**
   * Finds a node an IMPORT statement brings in from an Inline.
   *
   * @param name the name the IMPORT gives it in this scene
   * @return the node
   * @throws InvalidNodeException if there is no such import or its Inline is not loaded
   */
  X3DNode getImportedNode(String name);

  /**
   * Removes an IMPORT.
   *
   * @param importName the name it gives the node in this scene
   */
  void removeImportedNode(String importName);

  /**
   * Imports a node from an Inline, replacing an import of the same name.
   *
   * @param exportedName the name the Inline's scene exports the node under
   * @param importedName the name it gets in this scene
   * @param inline the Inline; it must be loaded and have a DEF name
   */
  void updateImportedNode(String exportedName, String importedName, X3DNode inline);

  /**
   * Gives a node a DEF name, taking it from the node that had it.
   *
   * @param nodeName the DEF name
   * @param node the node
   */
  void updateNamedNode(String nodeName, X3DNode node);

  /**
   * Removes a DEF name. The node stays in the scene.
   *
   * @param name the DEF name
   * @throws InvalidNodeException if no node has that name
   */
  void removeNamedNode(String name);

  /** {@return the scene's root nodes} */
  X3DNode[] getRootNodes();

  /**
   * Makes a node with default field values. It joins the scene when the Script puts it there: with
   * addRootNode, or in a field of a node that is in the scene.
   *
   * @param name the node type, such as "Transform"
   * @return the node
   * @throws InvalidNodeException if there is no such node type
   */
  X3DNode createNode(String name);

  /**
   * Makes an instance of the PROTO, or else the EXTERNPROTO, of that name, with the interface's
   * default values. It joins the scene as a node from createNode does.
   *
   * @param name the declaration's name
   * @return the instance
   * @throws InvalidNodeException if there is no such declaration, or it is an EXTERNPROTO that is
   *     not loaded yet; the call then starts the load
   */
  X3DProtoInstance createProto(String name);
}
