package org.web3d.x3d.sai;

/** An MFDouble field. */
public interface MFDouble extends MField {
  void getValue(double[] values);

  double get1Value(int index);

  void setValue(int size, double[] values);

  void set1Value(int index, double value);

  void append(double value);
}
