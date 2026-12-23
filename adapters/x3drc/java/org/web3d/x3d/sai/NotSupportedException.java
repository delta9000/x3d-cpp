package org.web3d.x3d.sai;

/** The browser does not have this service, profile or component level. */
public class NotSupportedException extends X3DException {
  private static final long serialVersionUID = 1;

  /** An exception without a message. */
  public NotSupportedException() {}

  /**
   * An exception with a message.
   *
   * @param msg the message
   */
  public NotSupportedException(String msg) { super(msg); }
}
