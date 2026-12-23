package org.web3d.x3d.sai;

/** An SFBool field. */
public interface SFBool extends X3DField {
  /** {@return the field's value} */
  boolean getValue();

  /**
   * Writes the field.
   *
   * @param value the new value
   */
  void setValue(boolean value);
}
