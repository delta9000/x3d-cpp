package org.web3d.x3d.sai;

/** An SFVec3d field. */
public interface SFVec3d extends X3DField {
  void getValue(double[] value);

  void setValue(double[] value);
}
