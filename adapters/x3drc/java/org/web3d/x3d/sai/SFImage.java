package org.web3d.x3d.sai;

import java.awt.image.RenderedImage;
import java.awt.image.WritableRenderedImage;

/**
 * An SFImage field. Pixels are X3D's packed integers, one per pixel, rows bottom to top;
 * the RenderedImage forms are top to bottom, as java.awt.image stores them.
 */
public interface SFImage extends X3DField {
  int getWidth();

  int getHeight();

  int getComponents();

  void getPixels(int[] pixels);

  WritableRenderedImage getImage();

  void setImage(RenderedImage img);

  void setSubImage(RenderedImage img, int srcWidth, int srcHeight, int srcXOffset, int srcYOffset,
      int destXOffset, int destYOffset);

  void setValue(int width, int height, int components, int[] pixels);
}
