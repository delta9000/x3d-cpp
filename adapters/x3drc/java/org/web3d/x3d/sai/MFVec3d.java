package org.web3d.x3d.sai;

/** An MFVec3d field; the double[] forms of getValue and setValue are flat. */
public interface MFVec3d extends MField {
  void getValue(double[][] values);

  void getValue(double[] values);

  void get1Value(int index, double[] value);

  void setValue(int size, double[][] values);

  void setValue(int size, double[] values);

  void set1Value(int index, double[] value);

  void append(double[] value);
}
