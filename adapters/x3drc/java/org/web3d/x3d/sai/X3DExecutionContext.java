package org.web3d.x3d.sai;

/** The scene a Script runs in. */
public interface X3DExecutionContext {
  int NO_SCENE = 0, SCRIPTED_ENCODING = 1, ASCII_ENCODING = 2, VRML_ENCODING = 3, XML_ENCODING = 4,
      BINARY_ENCODING = 5, BIFS_ENCODING = 6, LAST_STD_ENCODING = 127;

  /** The JSON encoding, which the Xj3D constants predate. */
  int JSON_ENCODING = 128;

  String getSpecificationVersion();

  int getEncoding();

  ProfileInfo getProfile();

  ComponentInfo[] getComponents();

  String getWorldURL();

  X3DRoute[] getRoutes();

  X3DRoute addRoute(X3DNode fromNode, String readableField, X3DNode toNode, String writableField);

  void removeRoute(X3DRoute route);

  String[] getProtosNames();

  X3DProtoDeclaration getProtoDeclaration(String name);

  /** Not provided: the runtime expands PROTO instances when the scene loads. */
  void updateProtoDeclaration(String name, X3DProtoDeclaration proto);

  /** Not provided: the runtime expands PROTO instances when the scene loads. */
  void removeProtoDeclaration(String name);

  String[] getExternProtoNames();

  X3DExternProtoDeclaration getExternProtoDeclaration(String name);

  /** Not provided: the runtime expands PROTO instances when the scene loads. */
  void updateExternProtoDeclaration(String name, X3DExternProtoDeclaration externproto);

  /** Not provided: the runtime expands PROTO instances when the scene loads. */
  void removeExternProtoDeclaration(String name);

  String[] getNamedNodes();

  X3DNode getNamedNode(String name);

  X3DNode getImportedNode(String name);

  void removeImportedNode(String importName);

  void updateImportedNode(String exportedName, String importedName, X3DNode inline);

  void updateNamedNode(String nodeName, X3DNode node);

  void removeNamedNode(String name);

  X3DNode[] getRootNodes();

  X3DNode createNode(String name);

  /** Not provided: the runtime expands PROTO instances when the scene loads. */
  X3DProtoInstance createProto(String name);
}
