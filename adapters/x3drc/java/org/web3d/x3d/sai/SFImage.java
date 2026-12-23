package org.web3d.x3d.sai;

import java.awt.image.RenderedImage;
import java.awt.image.WritableRenderedImage;

/**
 * An SFImage field. Pixels are X3D's packed integers, one per pixel, rows bottom to top;
 * the RenderedImage forms are top to bottom, as java.awt.image stores them.
 */
public interface SFImage extends X3DField {
  /** {@return the width in pixels} */
  int getWidth();

  /** {@return the height in pixels} */
  int getHeight();

  /** {@return the components per pixel: 1 grey, 2 grey and alpha, 3 RGB, 4 RGBA, 0 for an empty image} */
  int getComponents();

  /**
   * Reads the pixels.
   *
   * @param pixels receives them, packed; at least width * height long
   */
  void getPixels(int[] pixels);

  /** {@return a copy of the image; changing it does not change the field} */
  WritableRenderedImage getImage();

  /**
   * Replaces the image.
   *
   * @param img the new image
   */
  void setImage(RenderedImage img);

  /**
   * Copies part of an image over part of the field's image.
   *
   * @param img the image to copy from
   * @param srcWidth the width of the part to copy
   * @param srcHeight the height of the part to copy
   * @param srcXOffset the part's left column in img
   * @param srcYOffset the part's top row in img
   * @param destXOffset the column of the field's image it goes to
   * @param destYOffset the row, from the top, of the field's image it goes to
   */
  void setSubImage(RenderedImage img, int srcWidth, int srcHeight, int srcXOffset, int srcYOffset,
      int destXOffset, int destYOffset);

  /**
   * Replaces the image from packed pixels.
   *
   * @param width the width in pixels
   * @param height the height in pixels
   * @param components the components per pixel, 1 to 4
   * @param pixels the packed pixels, rows bottom to top; at least width * height long
   */
  void setValue(int width, int height, int components, int[] pixels);
}
