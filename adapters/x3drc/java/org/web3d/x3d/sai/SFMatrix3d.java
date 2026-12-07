package org.web3d.x3d.sai;

/** An SFMatrix3d field: 9 values in X3D order. */
public interface SFMatrix3d extends X3DField {
  void getValue(double[] value);

  void setValue(double[] value);
}
