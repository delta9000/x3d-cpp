package org.web3d.x3d.sai;

/** An MFInt32 field. */
public interface MFInt32 extends MField {
  void getValue(int[] values);

  int get1Value(int index);

  void setValue(int size, int[] values);

  void set1Value(int index, int value);

  void append(int value);
}
