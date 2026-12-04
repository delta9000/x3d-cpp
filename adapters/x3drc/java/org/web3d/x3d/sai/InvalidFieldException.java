package org.web3d.x3d.sai;

/** No such field, or the wrong kind of field. */
public class InvalidFieldException extends X3DException {
  public InvalidFieldException() {}

  public InvalidFieldException(String msg) { super(msg); }
}
