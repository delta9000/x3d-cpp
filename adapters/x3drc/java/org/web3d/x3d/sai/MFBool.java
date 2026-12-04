package org.web3d.x3d.sai;

/** An MFBool field. */
public interface MFBool extends MField {
  void getValue(boolean[] values);

  boolean get1Value(int index);

  void setValue(int size, boolean[] values);

  void set1Value(int index, boolean value);

  void append(boolean value);
}
