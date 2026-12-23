package org.web3d.x3d.sai;

/** Receives the events of a field, as {@link X3DField#addX3DEventListener} describes. */
public interface X3DFieldEventListener extends java.util.EventListener {
  /**
   * Called for each event, inside the cascade that carries it.
   *
   * @param evt the event; its source is the field
   */
  void readableFieldChanged(X3DFieldEvent evt);
}
