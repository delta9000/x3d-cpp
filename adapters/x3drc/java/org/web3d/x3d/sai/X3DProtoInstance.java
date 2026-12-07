package org.web3d.x3d.sai;

/** An instance of a PROTO. The runtime expands instances at load, so none is created here. */
public interface X3DProtoInstance extends X3DNode {
  int[] getImplementationTypes();
}
