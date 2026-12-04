package org.web3d.x3d.sai;

/** An SFVec4d field. */
public interface SFVec4d extends X3DField {
  void getValue(double[] value);

  void setValue(double[] value);
}
