package org.web3d.x3d.sai;

/** Name, access type and type of a field. */
public interface X3DFieldDefinition {
  String getName();

  int getAccessType();

  int getFieldType();

  String getFieldTypeString();
}
