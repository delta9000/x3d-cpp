package org.web3d.x3d.sai;

/**
 * Base of the exceptions the SAI throws. They are unchecked. One that leaves a Script's method ends
 * that call: the runtime logs it with the Script's name and source line, and the Script keeps
 * getting events.
 */
public class X3DException extends RuntimeException {
  private static final long serialVersionUID = 1;

  /** An exception without a message. */
  public X3DException() {}

  /**
   * An exception with a message.
   *
   * @param msg the message
   */
  public X3DException(String msg) { super(msg); }
}
