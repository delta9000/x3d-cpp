package org.web3d.x3d.sai;

/** A Script program that also runs prepareEvents once per timestamp. */
public interface X3DPerFrameObserverScript extends X3DScriptImplementation {
  void prepareEvents();
}
