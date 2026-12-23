package org.web3d.x3d.sai;

/** An SFMatrix3d field: nine values in X3D order. */
public interface SFMatrix3d extends X3DField {
  /**
   * Reads the field.
   *
   * @param value receives the 9 components; at least 9 long
   */
  void getValue(double[] value);

  /**
   * Writes the field.
   *
   * @param value the 9 components; elements after them are ignored
   */
  void setValue(double[] value);
}
