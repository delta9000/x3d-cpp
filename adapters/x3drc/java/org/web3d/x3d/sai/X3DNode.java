package org.web3d.x3d.sai;

/**
 * A node of the scene. The host gives one object per node, so two references to one node are
 * equal with ==.
 */
public interface X3DNode {
  /** {@return the node type name, such as "Transform"; for a PROTO instance, the PROTO's name} */
  String getNodeName();

  /** {@return the node's fields, those a Script or PROTO declares included} */
  X3DFieldDefinition[] getFieldDefinitions();

  /**
   * Finds a field. Cast the result to the interface of the field's type: {@code (SFVec3f)
   * node.getField("translation")}.
   *
   * @param name the field's name; for an inputOutput field also its set_ and _changed forms
   * @return the field
   * @throws InvalidFieldException if the node has no such field
   */
  X3DField getField(String name);

  /**
   * Writes the metadata field.
   *
   * @param node a metadata node, or null
   */
  void setMetadata(X3DMetadataObject node);

  /** {@return the node in the metadata field, or null} */
  X3DMetadataObject getMetadata();

  /** Nodes of a running scene are realized; this does nothing. */
  void realize();

  /** {@return true, until dispose is called} */
  boolean isRealized();

  /**
   * Not provided: this binding has no node type constants. Use getNodeName.
   *
   * @return nothing
   * @throws NotSupportedException always
   */
  int[] getNodeType();

  /** Releases this handle, after which it throws InvalidNodeException; the node stays in the scene. */
  void dispose();
}
