package org.web3d.x3d.sai;

/** An SFVec4d field: x, y, z, w. */
public interface SFVec4d extends X3DField {
  /**
   * Reads the field.
   *
   * @param value receives the 4 components; at least 4 long
   */
  void getValue(double[] value);

  /**
   * Writes the field.
   *
   * @param value the 4 components; elements after them are ignored
   */
  void setValue(double[] value);
}
