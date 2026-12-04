package org.web3d.x3d.sai;

/** The scene a Script runs in: named nodes and ROUTEs. */
public interface X3DExecutionContext {
  X3DNode getNamedNode(String name);

  X3DRoute addRoute(X3DNode fromNode, String readableField, X3DNode toNode, String writableField);

  void removeRoute(X3DRoute route);
}
