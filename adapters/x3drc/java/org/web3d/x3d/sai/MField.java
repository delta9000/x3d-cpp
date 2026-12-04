package org.web3d.x3d.sai;

/** A multiple-valued field. */
public interface MField extends X3DField {
  int size();

  void clear();

  void remove(int index);
}
