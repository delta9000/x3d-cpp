package org.web3d.x3d.sai;

/** The value does not fit the field. */
public class InvalidFieldValueException extends X3DException {
  public InvalidFieldValueException() {}

  public InvalidFieldValueException(String msg) { super(msg); }
}
