package org.web3d.x3d.sai;

/** An MFInt32 field. */
public interface MFInt32 extends MField {
  /**
   * Reads every value.
   *
   * @param values receives them; at least size() long
   */
  void getValue(int[] values);

  /**
   * Reads one value.
   *
   * @param index which value, from 0
   * @return the value
   */
  int get1Value(int index);

  /**
   * Replaces the whole field.
   *
   * @param size the number of values to take from the array
   * @param values the new values
   */
  void setValue(int size, int[] values);

  /**
   * Replaces one value. The index must exist; append adds one.
   *
   * @param index which value, from 0
   * @param value the new value
   */
  void set1Value(int index, int value);

  /**
   * Adds a value at the end.
   *
   * @param value the value to add
   */
  void append(int value);
}
