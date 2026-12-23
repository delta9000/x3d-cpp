package org.web3d.x3d.sai;

/** The node, name or PROTO does not exist, was removed or was disposed of. */
public class InvalidNodeException extends X3DException {
  private static final long serialVersionUID = 1;

  /** An exception without a message. */
  public InvalidNodeException() {}

  /**
   * An exception with a message.
   *
   * @param msg the message
   */
  public InvalidNodeException(String msg) { super(msg); }
}
