package org.web3d.x3d.sai;

/** A node of the scene. */
public interface X3DNode {
  /** The node type name, e.g. "Transform". */
  String getNodeName();

  X3DFieldDefinition[] getFieldDefinitions();

  X3DField getField(String name);

  void setMetadata(X3DMetadataObject node);

  X3DMetadataObject getMetadata();

  /** Nodes of a running scene are realized; this does nothing. */
  void realize();

  boolean isRealized();

  /** Not provided: this binding has no node type constants. */
  int[] getNodeType();

  /** Releases this handle; the node stays in the scene. */
  void dispose();
}
