package org.web3d.x3d.sai;

/** An SFVec3f field. */
public interface SFVec3f extends X3DField {
  void getValue(float[] value);

  void setValue(float[] value);
}
