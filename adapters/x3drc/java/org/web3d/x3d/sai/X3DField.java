package org.web3d.x3d.sai;

/** A field of a node. */
public interface X3DField {
  X3DFieldDefinition getDefinition();

  boolean isReadable();

  boolean isWritable();

  void addX3DEventListener(X3DFieldEventListener l);

  void removeX3DEventListener(X3DFieldEventListener l);

  Object getUserData();

  void setUserData(Object data);
}
