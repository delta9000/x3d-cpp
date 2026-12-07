package org.web3d.x3d.sai;

/** An EXTERNPROTO declaration of the scene. */
public interface X3DExternProtoDeclaration extends X3DProtoDeclaration {
  int NOT_STARTED = 1, IN_PROGRESS = 2, LOAD_COMPLETE = 3, LOAD_FAILED = 4;

  int getLoadState();

  /** Loading follows the scene's own load; this returns at once. */
  void loadNow();

  String[] getURLs();
}
