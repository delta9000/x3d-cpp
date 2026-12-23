package org.web3d.x3d.sai;

/** A profile and the components it holds. */
public interface ProfileInfo {
  /** {@return the profile's name, such as "Immersive"} */
  String getName();

  /** {@return the profile's name: the runtime keeps no other title} */
  String getTitle();

  /** {@return the components the profile holds, with their levels} */
  ComponentInfo[] getComponents();

  /** {@return the profile as the X3D element names it in XML: {@code profile='Immersive'}} */
  String toX3DString();
}
