package org.web3d.x3d.sai;

/** A profile and the components it holds. */
public interface ProfileInfo {
  String getName();

  String getTitle();

  ComponentInfo[] getComponents();

  /** The profile as the X3D element names it in XML: profile='Immersive'. */
  String toX3DString();
}
