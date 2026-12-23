package org.web3d.x3d.sai;

/**
 * The SAI was called outside an event, or from another thread. Call it only from the methods the
 * host calls (setFields, initialize, prepareEvents, a listener, eventsProcessed, shutdown), on the
 * thread that called them.
 */
public class InvalidOperationTimingException extends X3DException {
  private static final long serialVersionUID = 1;

  /** An exception without a message. */
  public InvalidOperationTimingException() {}

  /**
   * An exception with a message.
   *
   * @param msg the message
   */
  public InvalidOperationTimingException(String msg) { super(msg); }
}
