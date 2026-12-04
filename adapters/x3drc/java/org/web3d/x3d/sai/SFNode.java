package org.web3d.x3d.sai;

/** An SFNode field. */
public interface SFNode extends X3DField {
  X3DNode getValue();

  void setValue(X3DNode value);
}
