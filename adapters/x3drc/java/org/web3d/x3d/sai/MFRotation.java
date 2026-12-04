package org.web3d.x3d.sai;

/** An MFRotation field; the float[] forms of getValue and setValue are flat. */
public interface MFRotation extends MField {
  void getValue(float[][] values);

  void getValue(float[] values);

  void get1Value(int index, float[] value);

  void setValue(int size, float[][] values);

  void setValue(int size, float[] values);

  void set1Value(int index, float[] value);

  void append(float[] value);
}
