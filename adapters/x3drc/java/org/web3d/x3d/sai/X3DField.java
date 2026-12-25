package org.web3d.x3d.sai;

/**
 * A field of a node. Cast it to the interface of its type, such as {@link SFVec3f}, to read and
 * write its value.
 *
 * <p>A value a Script writes to its own outputOnly or inputOutput field goes out as an event with
 * the timestamp of the event being handled; when it writes a field twice in one call, the last
 * value goes out. A write to another node's field needs directOutput TRUE and reaches the node when
 * the call returns, so a read before then gives the previous value.
 */
public interface X3DField {
  /** {@return the field's name, access type and type} */
  X3DFieldDefinition getDefinition();

  /** {@return whether the field has a value to read; an inputOnly field has none} */
  boolean isReadable();

  /**
   * {@return whether a Script may write the field: on the Script itself an outputOnly or inputOutput
   * field, on another node any field but an outputOnly one}
   */
  boolean isWritable();

  /**
   * Starts telling a listener of this field's events. On the Script's own fields it hears the
   * events the scene sends in, not the Script's own writes. On another node's readable field it
   * hears each event of that field as the runtime delivers it.
   *
   * @param l the listener; adding one twice has no effect
   */
  void addX3DEventListener(X3DFieldEventListener l);

  /**
   * Stops telling a listener.
   *
   * @param l the listener
   */
  void removeX3DEventListener(X3DFieldEventListener l);

  /** {@return the object setUserData stored, or null} */
  Object getUserData();

  /**
   * Stores an object with this field; X3DFieldEvent.getData returns it to listeners.
   *
   * @param data any object, or null
   */
  void setUserData(Object data);
}
