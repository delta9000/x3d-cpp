package org.web3d.x3d.sai;

/** An SFTime field: a time in seconds. */
public interface SFTime extends X3DField {
  /** {@return the field's value} */
  double getValue();

  /**
   * Writes the field.
   *
   * @param value the new value
   */
  void setValue(double value);
}
