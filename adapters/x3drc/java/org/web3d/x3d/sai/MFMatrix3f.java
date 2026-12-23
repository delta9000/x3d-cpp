package org.web3d.x3d.sai;

/**
 * An MFMatrix3f field. Each value has 9 components: nine values in X3D order. The two-dimensional forms of getValue
 * and setValue hold one value per row; the flat forms hold the values one after another.
 */
public interface MFMatrix3f extends MField {
  /**
   * Reads every value.
   *
   * @param values receives them; at least size() rows of 9
   */
  void getValue(float[][] values);

  /**
   * Reads every value, flat.
   *
   * @param values receives them; at least 9 * size() long
   */
  void getValue(float[] values);

  /**
   * Reads one value.
   *
   * @param index which value, from 0
   * @param value receives its 9 components
   */
  void get1Value(int index, float[] value);

  /**
   * Replaces the whole field.
   *
   * @param size the number of values to take from the array
   * @param values one value per row
   */
  void setValue(int size, float[][] values);

  /**
   * Replaces the whole field from a flat array.
   *
   * @param size the number of values (not components) to take from the array
   * @param values the values one after another; at least 9 * size long
   */
  void setValue(int size, float[] values);

  /**
   * Replaces one value. The index must exist; append adds one.
   *
   * @param index which value, from 0
   * @param value its 9 components
   */
  void set1Value(int index, float[] value);

  /**
   * Adds a value at the end.
   *
   * @param value its 9 components
   */
  void append(float[] value);
}
