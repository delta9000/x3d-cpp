package org.web3d.x3d.sai;

/** An MFNode field. */
public interface MFNode extends MField {
  void getValue(X3DNode[] values);

  X3DNode get1Value(int index);

  void setValue(int size, X3DNode[] values);

  void set1Value(int index, X3DNode value);

  void append(X3DNode value);
}
