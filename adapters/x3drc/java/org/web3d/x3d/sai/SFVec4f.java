package org.web3d.x3d.sai;

/** An SFVec4f field. */
public interface SFVec4f extends X3DField {
  void getValue(float[] value);

  void setValue(float[] value);
}
