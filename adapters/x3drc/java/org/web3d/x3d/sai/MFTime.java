package org.web3d.x3d.sai;

/** An MFTime field. */
public interface MFTime extends MField {
  void getValue(double[] values);

  double get1Value(int index);

  void setValue(int size, double[] values);

  void set1Value(int index, double value);

  void append(double value);
}
