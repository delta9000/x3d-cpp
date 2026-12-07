package org.web3d.x3d.sai;

/** A PROTO declaration of the scene. */
public interface X3DProtoDeclaration {
  String getProtoName();

  /** Not provided: this binding has no node type constants. */
  int[] getNodeType();

  X3DFieldDefinition[] getFieldDefinitions();

  /** Not provided: the runtime expands PROTO instances when the scene loads. */
  X3DProtoInstance createInstance();

  void dispose();
}
