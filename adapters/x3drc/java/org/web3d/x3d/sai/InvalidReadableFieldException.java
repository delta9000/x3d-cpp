package org.web3d.x3d.sai;

/** The field cannot be read. This host does not throw it; it is here for programs that catch it. */
public class InvalidReadableFieldException extends X3DException {
  private static final long serialVersionUID = 1;

  /** An exception without a message. */
  public InvalidReadableFieldException() {}

  /**
   * An exception with a message.
   *
   * @param msg the message
   */
  public InvalidReadableFieldException(String msg) { super(msg); }
}
