package org.web3d.x3d.sai;

/** A component at a support level. */
public interface ComponentInfo {
  String getName();

  int getLevel();

  String getTitle();

  /** The url of the component's provider; empty for components of the standard. */
  String getProviderURL();

  /** The component element, as XML. */
  String toX3DString();
}
