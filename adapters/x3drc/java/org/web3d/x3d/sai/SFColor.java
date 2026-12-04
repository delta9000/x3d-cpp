package org.web3d.x3d.sai;

/** An SFColor field. */
public interface SFColor extends X3DField {
  void getValue(float[] value);

  void setValue(float[] value);
}
