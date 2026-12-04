package org.web3d.x3d.sai;

/** The node does not exist or was removed. */
public class InvalidNodeException extends X3DException {
  public InvalidNodeException() {}

  public InvalidNodeException(String msg) { super(msg); }
}
