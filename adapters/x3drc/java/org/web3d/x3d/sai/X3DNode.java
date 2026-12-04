package org.web3d.x3d.sai;

/** A node of the scene. */
public interface X3DNode {
  /** The node type name, e.g. "Transform". */
  String getNodeName();

  X3DField getField(String name);
}
