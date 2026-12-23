package org.web3d.x3d.sai;

/** A url or stream that cannot be read. */
public class InvalidURLException extends X3DException {
  private static final long serialVersionUID = 1;

  /**
   * An exception with a message.
   *
   * @param msg the message
   */
  public InvalidURLException(String msg) { super(msg); }
}
