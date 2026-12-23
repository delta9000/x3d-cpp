package org.web3d.x3d.sai;

/** An SFString field. */
public interface SFString extends X3DField {
  /** {@return the field's value} */
  String getValue();

  /**
   * Writes the field.
   *
   * @param value the new value
   */
  void setValue(String value);
}
