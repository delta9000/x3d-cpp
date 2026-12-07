package org.web3d.x3d.sai;

import java.util.Map;

/** A scene: an execution context with root nodes, metadata and exports. */
public interface X3DScene extends X3DExecutionContext {
  void addMetaData(String name, String value);

  Map<String, String> getMetaData();

  void removeMetaData(String name);

  X3DNode getExportedNode(String name);

  String[] getExportedNodes();

  void updateExportedNode(String localName, String exportName);

  void removeExportedNode(String name);

  void addRootNode(X3DNode node);

  void removeRootNode(X3DNode node);
}
