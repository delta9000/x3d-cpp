package org.web3d.x3d.sai;

/** The node has no field of that name. */
public class InvalidFieldException extends X3DException {
  private static final long serialVersionUID = 1;

  /** An exception without a message. */
  public InvalidFieldException() {}

  /**
   * An exception with a message.
   *
   * @param msg the message
   */
  public InvalidFieldException(String msg) { super(msg); }
}
