package org.web3d.x3d.sai;

import java.util.Map;

/**
 * A scene: an execution context with root nodes, metadata and exports. The object {@link
 * Browser#getExecutionContext} returns is one, and there the methods that change it need
 * directOutput TRUE on the Script node. A scene a Script built takes
 * changes without it, ROUTEs excepted.
 */
public interface X3DScene extends X3DExecutionContext {
  /**
   * Adds a meta statement.
   *
   * @param name its name
   * @param value its content
   */
  void addMetaData(String name, String value);

  /** {@return a copy of the meta statements: content by name} */
  Map<String, String> getMetaData();

  /**
   * Removes a meta statement.
   *
   * @param name its name
   */
  void removeMetaData(String name);

  /**
   * Finds a node this scene exports.
   *
   * @param name the exported name
   * @return the node
   * @throws InvalidNodeException if the scene exports none of that name
   */
  X3DNode getExportedNode(String name);

  /** {@return the exported names} */
  String[] getExportedNodes();

  /**
   * Exports a node, replacing an export of the same name.
   *
   * @param localName the node's DEF name
   * @param exportName the name other scenes import it by
   */
  void updateExportedNode(String localName, String exportName);

  /**
   * Removes an export.
   *
   * @param name the exported name
   */
  void removeExportedNode(String name);

  /**
   * Adds a root node to the scene.
   *
   * @param node the node
   */
  void addRootNode(X3DNode node);

  /**
   * Takes a root node out of the scene. The node still exists and can be added again.
   *
   * @param node the node
   */
  void removeRootNode(X3DNode node);
}
