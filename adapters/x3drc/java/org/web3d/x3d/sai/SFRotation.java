package org.web3d.x3d.sai;

/** An SFRotation field: axis x, y, z, then the angle in radians. */
public interface SFRotation extends X3DField {
  /**
   * Reads the field.
   *
   * @param value receives the 4 components; at least 4 long
   */
  void getValue(float[] value);

  /**
   * Writes the field.
   *
   * @param value the 4 components; elements after them are ignored
   */
  void setValue(float[] value);
}
