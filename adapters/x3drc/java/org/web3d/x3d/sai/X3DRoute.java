package org.web3d.x3d.sai;

/** A ROUTE, from addRoute or getRoutes. */
public interface X3DRoute {
  /** {@return the node that sends} */
  X3DNode getSourceNode();

  /** {@return the field that sends} */
  String getSourceField();

  /** {@return the node that receives} */
  X3DNode getDestinationNode();

  /** {@return the field that receives} */
  String getDestinationField();
}
