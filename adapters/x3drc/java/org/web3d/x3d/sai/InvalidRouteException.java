package org.web3d.x3d.sai;

/** The ROUTE is not valid: its two fields have different types. */
public class InvalidRouteException extends X3DException {
  private static final long serialVersionUID = 1;

  /** An exception without a message. */
  public InvalidRouteException() {}

  /**
   * An exception with a message.
   *
   * @param msg the message
   */
  public InvalidRouteException(String msg) { super(msg); }
}
