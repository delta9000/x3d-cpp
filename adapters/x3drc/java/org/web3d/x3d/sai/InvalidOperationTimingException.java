package org.web3d.x3d.sai;

/** The call is not allowed now (outside an event, or from another thread). */
public class InvalidOperationTimingException extends X3DException {
  public InvalidOperationTimingException() {}

  public InvalidOperationTimingException(String msg) { super(msg); }
}
