package org.web3d.x3d.sai;

/** An SFVec2d field: x, y. */
public interface SFVec2d extends X3DField {
  /**
   * Reads the field.
   *
   * @param value receives the 2 components; at least 2 long
   */
  void getValue(double[] value);

  /**
   * Writes the field.
   *
   * @param value the 2 components; elements after them are ignored
   */
  void setValue(double[] value);
}
