package org.web3d.x3d.sai;

import java.util.EventObject;

/** An event a field received. getSource returns the field, which holds the new value. */
public class X3DFieldEvent extends EventObject {
  private static final long serialVersionUID = 1;

  /** The timestamp. */
  private final double time;
  /** The field's user data. */
  private final transient Object data;

  /**
   * An event; the host makes these.
   *
   * @param src the field
   * @param ts the timestamp, in seconds
   * @param data the field's user data
   */
  public X3DFieldEvent(Object src, double ts, Object data) {
    super(src);
    this.time = ts;
    this.data = data;
  }

  /** {@return the event's timestamp, in seconds} */
  public double getTime() { return time; }

  /** {@return the user data of the field that received the event} */
  public Object getData() { return data; }
}
