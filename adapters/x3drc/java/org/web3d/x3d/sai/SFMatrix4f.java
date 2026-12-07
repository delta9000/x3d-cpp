package org.web3d.x3d.sai;

/** An SFMatrix4f field: 16 values in X3D order. */
public interface SFMatrix4f extends X3DField {
  void getValue(float[] value);

  void setValue(float[] value);
}
