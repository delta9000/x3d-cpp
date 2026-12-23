package org.web3d.x3d.sai;

/** Name, access type and type of a field. */
public interface X3DFieldDefinition {
  /** {@return the field's name} */
  String getName();

  /** {@return the access type, such as {@link X3DFieldTypes#INPUT_OUTPUT}} */
  int getAccessType();

  /** {@return the type, such as {@link X3DFieldTypes#SFVEC3F}} */
  int getFieldType();

  /** {@return the type's X3D name, such as "SFVec3f"} */
  String getFieldTypeString();
}
