package org.web3d.x3d.sai;

/** An SFNode field. */
public interface SFNode extends X3DField {
  /** {@return the node, or null when the field is empty} */
  X3DNode getValue();

  /**
   * Writes the field.
   *
   * @param value the node, or null to empty the field
   * @throws InvalidNodeException if the node is not one of this browser's
   */
  void setValue(X3DNode value);
}
