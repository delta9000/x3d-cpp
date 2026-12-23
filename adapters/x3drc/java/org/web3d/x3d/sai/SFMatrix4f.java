package org.web3d.x3d.sai;

/** An SFMatrix4f field: sixteen values in X3D order. */
public interface SFMatrix4f extends X3DField {
  /**
   * Reads the field.
   *
   * @param value receives the 16 components; at least 16 long
   */
  void getValue(float[] value);

  /**
   * Writes the field.
   *
   * @param value the 16 components; elements after them are ignored
   */
  void setValue(float[] value);
}
