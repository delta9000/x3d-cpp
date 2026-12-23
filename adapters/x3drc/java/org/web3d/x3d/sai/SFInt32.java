package org.web3d.x3d.sai;

/** An SFInt32 field. */
public interface SFInt32 extends X3DField {
  /** {@return the field's value} */
  int getValue();

  /**
   * Writes the field.
   *
   * @param value the new value
   */
  void setValue(int value);
}
