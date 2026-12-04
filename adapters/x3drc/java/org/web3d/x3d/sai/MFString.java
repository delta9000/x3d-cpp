package org.web3d.x3d.sai;

/** An MFString field. */
public interface MFString extends MField {
  void getValue(String[] values);

  String get1Value(int index);

  void setValue(int size, String[] values);

  void set1Value(int index, String value);

  void append(String value);
}
