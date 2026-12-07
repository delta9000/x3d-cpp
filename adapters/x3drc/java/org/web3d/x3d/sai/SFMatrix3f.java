package org.web3d.x3d.sai;

/** An SFMatrix3f field: 9 values in X3D order. */
public interface SFMatrix3f extends X3DField {
  void getValue(float[] value);

  void setValue(float[] value);
}
