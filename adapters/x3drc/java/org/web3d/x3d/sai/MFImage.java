package org.web3d.x3d.sai;

import java.awt.image.RenderedImage;
import java.awt.image.WritableRenderedImage;

/**
 * An MFImage field. size() counts images. The int forms without an image index work on the
 * flat X3D form: each image as width, height, components, then its pixels.
 */
public interface MFImage extends MField {
  int getWidth(int imgIndex);

  int getHeight(int imgIndex);

  int getComponents(int imgIndex);

  void getPixels(int imgIndex, int[] pixels);

  WritableRenderedImage getImage(int imgIndex);

  void setImage(int imgIndex, RenderedImage img);

  void setImage(RenderedImage[] img);

  void setSubImage(int imgIndex, RenderedImage img, int srcWidth, int srcHeight, int srcXOffset,
      int srcYOffset, int destXOffset, int destYOffset);

  void set1Value(int imgIndex, int width, int height, int components, int[] pixels);

  /** The flat form: its length, then getValue fills it. */
  int flatSize();

  void getValue(int[] value);

  void setValue(int numValues, int[] value);

  void set1Value(int index, int value);

  void append(int value);

  void insertValue(int index, int value);

  void removeValue(int index);
}
