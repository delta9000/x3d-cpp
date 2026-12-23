package org.web3d.x3d.sai;

/** A component at a support level. */
public interface ComponentInfo {
  /** {@return the component's name, such as "Rendering"} */
  String getName();

  /** {@return the support level} */
  int getLevel();

  /** {@return the component's name: the runtime keeps no other title} */
  String getTitle();

  /** {@return the url of the component's provider; empty for components of the standard} */
  String getProviderURL();

  /** {@return the component element, as XML} */
  String toX3DString();
}
