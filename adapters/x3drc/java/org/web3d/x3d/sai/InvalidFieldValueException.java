package org.web3d.x3d.sai;

/** The value does not fit the field: NaN or infinite numbers, or a malformed image. */
public class InvalidFieldValueException extends X3DException {
  private static final long serialVersionUID = 1;

  /** An exception without a message. */
  public InvalidFieldValueException() {}

  /**
   * An exception with a message.
   *
   * @param msg the message
   */
  public InvalidFieldValueException(String msg) { super(msg); }
}
