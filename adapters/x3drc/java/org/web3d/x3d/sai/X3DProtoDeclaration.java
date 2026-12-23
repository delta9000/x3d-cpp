package org.web3d.x3d.sai;

/** A PROTO declaration of the scene. */
public interface X3DProtoDeclaration {
  /** {@return the declaration's name} */
  String getProtoName();

  /**
   * Not provided: this binding has no node type constants.
   *
   * @return nothing
   * @throws NotSupportedException always
   */
  int[] getNodeType();

  /** {@return the fields of the PROTO's interface} */
  X3DFieldDefinition[] getFieldDefinitions();

  /**
   * Makes an instance with the interface's default values, outside the scene until it is added.
   *
   * @return the instance
   * @throws InvalidNodeException while an EXTERNPROTO is not loaded
   */
  X3DProtoInstance createInstance();

  /** Does nothing: the declaration stays in the scene. */
  void dispose();
}
