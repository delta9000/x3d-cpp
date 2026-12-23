package org.web3d.x3d.sai;

/** An SFVec2f field: x, y. */
public interface SFVec2f extends X3DField {
  /**
   * Reads the field.
   *
   * @param value receives the 2 components; at least 2 long
   */
  void getValue(float[] value);

  /**
   * Writes the field.
   *
   * @param value the 2 components; elements after them are ignored
   */
  void setValue(float[] value);
}
