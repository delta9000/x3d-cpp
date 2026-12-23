package org.web3d.x3d.sai;

/** An SFColor field: red, green, blue, each 0 to 1. */
public interface SFColor extends X3DField {
  /**
   * Reads the field.
   *
   * @param value receives the 3 components; at least 3 long
   */
  void getValue(float[] value);

  /**
   * Writes the field.
   *
   * @param value the 3 components; elements after them are ignored
   */
  void setValue(float[] value);
}
