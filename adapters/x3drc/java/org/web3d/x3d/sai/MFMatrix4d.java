package org.web3d.x3d.sai;

/** An MFMatrix4d field, 16 values per matrix in X3D order; the double[] forms of getValue and setValue are flat. */
public interface MFMatrix4d extends MField {
  void getValue(double[][] values);

  void getValue(double[] values);

  void get1Value(int index, double[] value);

  void setValue(int size, double[][] values);

  void setValue(int size, double[] values);

  void set1Value(int index, double[] value);

  void append(double[] value);
}
