package org.web3d.x3d.sai;

/** A ROUTE the Script added. */
public interface X3DRoute {
  X3DNode getSourceNode();

  String getSourceField();

  X3DNode getDestinationNode();

  String getDestinationField();
}
