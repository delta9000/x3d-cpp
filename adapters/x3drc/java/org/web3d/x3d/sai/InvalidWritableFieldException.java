package org.web3d.x3d.sai;

/**
 * The Script may not write there. On its own fields it writes outputOnly and inputOutput ones; a
 * change to another node or to the scene needs directOutput TRUE on the Script node.
 */
public class InvalidWritableFieldException extends X3DException {
  private static final long serialVersionUID = 1;

  /** An exception without a message. */
  public InvalidWritableFieldException() {}

  /**
   * An exception with a message.
   *
   * @param msg the message
   */
  public InvalidWritableFieldException(String msg) { super(msg); }
}
