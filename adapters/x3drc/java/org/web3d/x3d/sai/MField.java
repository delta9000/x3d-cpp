package org.web3d.x3d.sai;

/**
 * A multiple-valued field. An index outside the field throws ArrayIndexOutOfBoundsException. Each
 * call that changes a field writes the whole field, so build long values in an array and write
 * them with setValue.
 */
public interface MField extends X3DField {
  /** {@return the number of values} */
  int size();

  /** Removes every value. */
  void clear();

  /**
   * Removes one value; those after it move down.
   *
   * @param index which value, from 0
   */
  void remove(int index);
}
