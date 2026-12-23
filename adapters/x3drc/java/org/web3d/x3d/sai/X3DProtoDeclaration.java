package org.web3d.x3d.sai;

/** A PROTO declaration of the scene. */
public interface X3DProtoDeclaration {
  String getProtoName();

  /** Not provided: this binding has no node type constants. */
  int[] getNodeType();

  X3DFieldDefinition[] getFieldDefinitions();

  /**
   * A new instance with the interface's default values, outside the scene until it is
   * added. Throws InvalidNodeException while an EXTERNPROTO is not loaded.
   */
  X3DProtoInstance createInstance();

  void dispose();
}
