package org.web3d.x3d.sai;

/** An MFFloat field. */
public interface MFFloat extends MField {
  void getValue(float[] values);

  float get1Value(int index);

  void setValue(int size, float[] values);

  void set1Value(int index, float value);

  void append(float value);
}
