package org.web3d.x3d.sai;

/** An MFMatrix3f field, 9 values per matrix in X3D order; the float[] forms of getValue and setValue are flat. */
public interface MFMatrix3f extends MField {
  void getValue(float[][] values);

  void getValue(float[] values);

  void get1Value(int index, float[] value);

  void setValue(int size, float[][] values);

  void setValue(int size, float[] values);

  void set1Value(int index, float[] value);

  void append(float[] value);
}
