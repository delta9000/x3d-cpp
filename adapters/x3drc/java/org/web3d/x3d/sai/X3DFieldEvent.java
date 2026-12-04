package org.web3d.x3d.sai;

import java.util.EventObject;

/** An event delivered to a Script's field; the source is the field. */
public class X3DFieldEvent extends EventObject {
  private final double time;
  private final transient Object data;

  public X3DFieldEvent(Object src, double ts, Object data) {
    super(src);
    this.time = ts;
    this.data = data;
  }

  /** The event's timestamp. */
  public double getTime() { return time; }

  /** The user data of the field that received the event. */
  public Object getData() { return data; }
}
