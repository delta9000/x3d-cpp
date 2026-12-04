package org.web3d.x3d.sai;

/** An SFVec2d field. */
public interface SFVec2d extends X3DField {
  void getValue(double[] value);

  void setValue(double[] value);
}
