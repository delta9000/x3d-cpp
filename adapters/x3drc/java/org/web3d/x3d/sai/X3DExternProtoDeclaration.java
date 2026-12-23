package org.web3d.x3d.sai;

/** An EXTERNPROTO declaration of the scene. */
public interface X3DExternProtoDeclaration extends X3DProtoDeclaration {
  /** A load state: loading has not started. */
  int NOT_STARTED = 1;
  /** A load state: the definition is on its way. */
  int IN_PROGRESS = 2;
  /** A load state: instances can be made. */
  int LOAD_COMPLETE = 3;
  /** A load state: no url gave a definition. */
  int LOAD_FAILED = 4;

  /** {@return the load state now, one of the constants} */
  int getLoadState();

  /** Starts loading the definition and returns at once; see getLoadState on a later tick. */
  void loadNow();

  /** {@return the urls the definition loads from} */
  String[] getURLs();
}
