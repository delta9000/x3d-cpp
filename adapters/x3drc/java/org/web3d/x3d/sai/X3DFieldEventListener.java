package org.web3d.x3d.sai;

/** Receives the events delivered to a field. */
public interface X3DFieldEventListener extends java.util.EventListener {
  void readableFieldChanged(X3DFieldEvent evt);
}
