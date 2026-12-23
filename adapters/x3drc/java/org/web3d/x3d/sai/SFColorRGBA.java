package org.web3d.x3d.sai;

/** An SFColorRGBA field: red, green, blue, alpha, each 0 to 1. */
public interface SFColorRGBA extends X3DField {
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
