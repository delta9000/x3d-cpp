package org.web3d.x3d.sai;

/** A Script program that also runs once per tick, whether or not an event arrives. */
public interface X3DPerFrameObserverScript extends X3DScriptImplementation {
  /** Called once per tick, before the tick's events are delivered. */
  void prepareEvents();
}
