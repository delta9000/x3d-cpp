package org.web3d.x3d.sai;

/** An instance of a PROTO. Node handles of this binding implement it whatever their type. */
public interface X3DProtoInstance extends X3DNode {
  /**
   * Not provided: this binding has no node type constants.
   *
   * @return nothing
   * @throws NotSupportedException always
   */
  int[] getImplementationTypes();
}
