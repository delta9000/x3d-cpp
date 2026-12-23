package org.web3d.x3d.sai;

/** An SFMatrix3f field: nine values in X3D order. */
public interface SFMatrix3f extends X3DField {
  /**
   * Reads the field.
   *
   * @param value receives the 9 components; at least 9 long
   */
  void getValue(float[] value);

  /**
   * Writes the field.
   *
   * @param value the 9 components; elements after them are ignored
   */
  void setValue(float[] value);
}
