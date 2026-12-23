package org.web3d.x3d.sai;

/** An SFVec3d field: x, y, z. */
public interface SFVec3d extends X3DField {
  /**
   * Reads the field.
   *
   * @param value receives the 3 components; at least 3 long
   */
  void getValue(double[] value);

  /**
   * Writes the field.
   *
   * @param value the 3 components; elements after them are ignored
   */
  void setValue(double[] value);
}
