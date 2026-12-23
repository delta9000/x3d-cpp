package org.web3d.x3d.sai;

/** An MFNode field. */
public interface MFNode extends MField {
  /**
   * Reads every node.
   *
   * @param values receives them; at least size() long
   */
  void getValue(X3DNode[] values);

  /**
   * Reads one node.
   *
   * @param index which node, from 0
   * @return the node
   */
  X3DNode get1Value(int index);

  /**
   * Replaces the whole field.
   *
   * @param size the number of nodes to take from the array
   * @param values the new nodes
   */
  void setValue(int size, X3DNode[] values);

  /**
   * Replaces one node. The index must exist; append adds one.
   *
   * @param index which node, from 0
   * @param value the new node
   */
  void set1Value(int index, X3DNode value);

  /**
   * Adds a node at the end.
   *
   * @param value the node to add
   */
  void append(X3DNode value);
}
