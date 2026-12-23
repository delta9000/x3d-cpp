package org.web3d.x3d.sai;

/** An MFBool field. */
public interface MFBool extends MField {
  /**
   * Reads every value.
   *
   * @param values receives them; at least size() long
   */
  void getValue(boolean[] values);

  /**
   * Reads one value.
   *
   * @param index which value, from 0
   * @return the value
   */
  boolean get1Value(int index);

  /**
   * Replaces the whole field.
   *
   * @param size the number of values to take from the array
   * @param values the new values
   */
  void setValue(int size, boolean[] values);

  /**
   * Replaces one value. The index must exist; append adds one.
   *
   * @param index which value, from 0
   * @param value the new value
   */
  void set1Value(int index, boolean value);

  /**
   * Adds a value at the end.
   *
   * @param value the value to add
   */
  void append(boolean value);
}
