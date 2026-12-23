package org.web3d.x3d.sai;

import java.awt.image.RenderedImage;
import java.awt.image.WritableRenderedImage;

/**
 * An MFImage field. size() counts images. The int forms without an image index work on the
 * flat X3D form: each image as width, height, components, then its pixels. A change to the flat
 * form must leave whole images, else it throws InvalidFieldValueException.
 */
public interface MFImage extends MField {
  /**
   * The width of an image.
   *
   * @param imgIndex which image, from 0
   * @return the width in pixels
   */
  int getWidth(int imgIndex);

  /**
   * The height of an image.
   *
   * @param imgIndex which image, from 0
   * @return the height in pixels
   */
  int getHeight(int imgIndex);

  /**
   * The components per pixel of an image.
   *
   * @param imgIndex which image, from 0
   * @return 1 grey, 2 grey and alpha, 3 RGB, 4 RGBA, 0 for an empty image
   */
  int getComponents(int imgIndex);

  /**
   * Reads the pixels of an image.
   *
   * @param imgIndex which image, from 0
   * @param pixels receives them, packed, rows bottom to top; at least width * height long
   */
  void getPixels(int imgIndex, int[] pixels);

  /**
   * An image as java.awt.image holds it, rows top to bottom.
   *
   * @param imgIndex which image, from 0
   * @return a copy; changing it does not change the field
   */
  WritableRenderedImage getImage(int imgIndex);

  /**
   * Replaces one image.
   *
   * @param imgIndex which image, from 0
   * @param img the new image
   */
  void setImage(int imgIndex, RenderedImage img);

  /**
   * Replaces the whole field.
   *
   * @param img the new images
   */
  void setImage(RenderedImage[] img);

  /**
   * Copies part of an image over part of one of the field's images.
   *
   * @param imgIndex which image, from 0
   * @param img the image to copy from
   * @param srcWidth the width of the part to copy
   * @param srcHeight the height of the part to copy
   * @param srcXOffset the part's left column in img
   * @param srcYOffset the part's top row in img
   * @param destXOffset the column of the field's image it goes to
   * @param destYOffset the row, from the top, of the field's image it goes to
   */
  void setSubImage(int imgIndex, RenderedImage img, int srcWidth, int srcHeight, int srcXOffset,
      int srcYOffset, int destXOffset, int destYOffset);

  /**
   * Replaces one image from packed pixels.
   *
   * @param imgIndex which image, from 0
   * @param width the width in pixels
   * @param height the height in pixels
   * @param components the components per pixel, 1 to 4
   * @param pixels the packed pixels, rows bottom to top; at least width * height long
   */
  void set1Value(int imgIndex, int width, int height, int components, int[] pixels);

  /** {@return the length of the flat form} */
  int flatSize();

  /**
   * Reads the flat form.
   *
   * @param value receives it; at least flatSize() long
   */
  void getValue(int[] value);

  /**
   * Replaces the whole field from the flat form.
   *
   * @param numValues the number of integers to take from the array
   * @param value the flat form
   */
  void setValue(int numValues, int[] value);

  /**
   * Replaces one integer of the flat form.
   *
   * @param index its position in the flat form, from 0
   * @param value the new integer
   */
  void set1Value(int index, int value);

  /**
   * Adds an integer to the end of the flat form.
   *
   * @param value the integer
   */
  void append(int value);

  /**
   * Inserts an integer into the flat form.
   *
   * @param index the position it gets, from 0
   * @param value the integer
   */
  void insertValue(int index, int value);

  /**
   * Removes an integer from the flat form.
   *
   * @param index its position, from 0
   */
  void removeValue(int index);
}
