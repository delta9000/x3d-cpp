package org.web3d.x3d.sai;

/** An SFMatrix4d field: 16 values in X3D order. */
public interface SFMatrix4d extends X3DField {
  void getValue(double[] value);

  void setValue(double[] value);
}
