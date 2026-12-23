package org.web3d.x3d.sai;

/** An SFFloat field. */
public interface SFFloat extends X3DField {
  /** {@return the field's value} */
  float getValue();

  /**
   * Writes the field.
   *
   * @param value the new value
   */
  void setValue(float value);
}
