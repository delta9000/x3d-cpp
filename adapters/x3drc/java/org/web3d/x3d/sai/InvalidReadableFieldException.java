package org.web3d.x3d.sai;

/** The field has no value to read: it is an inputOnly field of another node. */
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
