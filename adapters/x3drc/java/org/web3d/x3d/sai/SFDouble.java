package org.web3d.x3d.sai;

/** An SFDouble field. */
public interface SFDouble extends X3DField {
  /** {@return the field's value} */
  double getValue();

  /**
   * Writes the field.
   *
   * @param value the new value
   */
  void setValue(double value);
}
