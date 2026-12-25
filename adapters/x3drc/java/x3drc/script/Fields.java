package x3drc.script;

import java.awt.image.BufferedImage;
import java.awt.image.ColorModel;
import java.awt.image.RenderedImage;
import java.awt.image.WritableRenderedImage;
import java.util.ArrayList;
import java.util.List;
import java.util.Map;
import org.web3d.x3d.sai.*;

/**
 * The typed SAI field classes, over wire values: Double, Boolean, String, a List for MF and
 * vector types (flat, in X3D component order), {"$ref": handle} or null for nodes.
 */
final class Fields {
  private Fields() {}

  /** Where a field's value lives: the Script's own copy, or a node in the runtime. */
  interface Backing {
    Object get(Base f);

    void set(Base f, Object wire);

    boolean local();

    X3DNode node(Object ref);

    Object ref(X3DNode node);

    /** Start (on) or stop listening to a field of another node; nothing for the Script's own. */
    void watch(Base f, boolean on);
  }

  abstract static class Base implements X3DField, X3DFieldDefinition {
    final String name, type;
    final int access;
    final Backing backing;
    private Object userData;
    final List<X3DFieldEventListener> listeners = new ArrayList<>();

    Base(String name, String type, int access, Backing backing) {
      this.name = name;
      this.type = type;
      this.access = access;
      this.backing = backing;
    }

    Object raw() { return backing.get(this); }

    void put(Object wire) { backing.set(this, wire); }

    @SuppressWarnings("unchecked")
    List<Object> list() {
      Object v = raw();
      return new Elements(v instanceof List ? (List<Object>) v : List.of());
    }

    @Override public X3DFieldDefinition getDefinition() { return this; }

    @Override public String getName() { return name; }

    @Override public int getAccessType() { return access; }

    @Override public int getFieldType() { return typeCode(type); }

    @Override public String getFieldTypeString() { return type; }

    /** inputOnly fields hold no value; a Script reads its own initializeOnly fields only. */
    @Override public boolean isReadable() {
      if (access == X3DFieldTypes.INPUT_ONLY) return false;
      return access != X3DFieldTypes.INITIALIZE_ONLY || backing.local();
    }

    /** A Script sends from its own output fields, and into any field of another node but an outputOnly one. */
    @Override public boolean isWritable() {
      if (!backing.local()) return access != X3DFieldTypes.OUTPUT_ONLY;
      return access == X3DFieldTypes.OUTPUT_ONLY || access == X3DFieldTypes.INPUT_OUTPUT;
    }

    /**
     * A listener on another node's field is told of each event that field gets, at its
     * timestamp, while the runtime delivers it.
     */
    @Override public void addX3DEventListener(X3DFieldEventListener l) {
      if (l == null || listeners.contains(l)) return;
      if (listeners.isEmpty()) backing.watch(this, true);
      listeners.add(l);
    }

    @Override public void removeX3DEventListener(X3DFieldEventListener l) {
      if (listeners.remove(l) && listeners.isEmpty()) backing.watch(this, false);
    }

    @Override public Object getUserData() { return userData; }

    @Override public void setUserData(Object data) { userData = data; }

    /** Elements per MF entry for tuple types, 1 otherwise. */
    int tuple() {
      switch (type.substring(2)) {
        case "Vec2f": case "Vec2d": return 2;
        case "Vec3f": case "Vec3d": case "Color": return 3;
        case "Vec4f": case "Vec4d": case "ColorRGBA": case "Rotation": return 4;
        case "Matrix3f": case "Matrix3d": return 9;
        case "Matrix4f": case "Matrix4d": return 16;
        default: return 1;
      }
    }

    public int size() { return list().size() / tuple(); }

    public void clear() { put(new ArrayList<>()); }

    public void remove(int index) {
      List<Object> l = list();
      int t = tuple();
      if (index < 0 || (index + 1) * t > l.size()) throw new ArrayIndexOutOfBoundsException(index);
      l.subList(index * t, (index + 1) * t).clear();
      put(l);
    }

    @Override public String toString() { return name + "=" + Json.write(raw()); }
  }

  /** A field's elements. An index outside them throws what an array access would, as the SAI does. */
  private static final class Elements extends ArrayList<Object> {
    private static final long serialVersionUID = 1;

    Elements(List<Object> values) { super(values); }

    @Override public Object get(int i) { return super.get(check(i)); }

    @Override public Object set(int i, Object v) { return super.set(check(i), v); }

    private int check(int i) {
      if (i < 0 || i >= size()) throw new ArrayIndexOutOfBoundsException(i);
      return i;
    }
  }

  /** The X3DFieldTypes constant of a type name. */
  static int typeCode(String type) {
    try {
      return X3DFieldTypes.class.getField(type.toUpperCase(java.util.Locale.ROOT)).getInt(null);
    } catch (ReflectiveOperationException e) {
      return X3DFieldTypes.UNKNOWN;
    }
  }

  static double num(Object o) {
    if (o instanceof Number) return ((Number) o).doubleValue();
    if (o instanceof String) return Double.parseDouble((String) o); // "NaN", "Infinity"
    throw new InvalidFieldValueException("not a number: " + o);
  }

  static List<Object> nums(float[] v, int n) {
    if (v.length < n) throw new ArrayIndexOutOfBoundsException(n - 1);
    List<Object> l = new ArrayList<>();
    for (int i = 0; i < n; i++) l.add((double) v[i]);
    return l;
  }

  static List<Object> nums(double[] v, int n) {
    if (v.length < n) throw new ArrayIndexOutOfBoundsException(n - 1);
    List<Object> l = new ArrayList<>();
    for (int i = 0; i < n; i++) l.add(v[i]);
    return l;
  }

  // ---- SF ----------------------------------------------------------------------

  static final class SFBoolImpl extends Base implements SFBool {
    SFBoolImpl(String n, String t, int a, Backing b) { super(n, t, a, b); }
    public boolean getValue() { return Boolean.TRUE.equals(raw()); }
    public void setValue(boolean v) { put(v); }
  }

  static final class SFInt32Impl extends Base implements SFInt32 {
    SFInt32Impl(String n, String t, int a, Backing b) { super(n, t, a, b); }
    public int getValue() { return (int) num(raw()); }
    public void setValue(int v) { put((double) v); }
  }

  static final class SFFloatImpl extends Base implements SFFloat {
    SFFloatImpl(String n, String t, int a, Backing b) { super(n, t, a, b); }
    public float getValue() { return (float) num(raw()); }
    public void setValue(float v) { put((double) v); }
  }

  static final class SFDoubleImpl extends Base implements SFDouble, SFTime {
    SFDoubleImpl(String n, String t, int a, Backing b) { super(n, t, a, b); }
    public double getValue() { return num(raw()); }
    public void setValue(double v) { put(v); }
  }

  static final class SFStringImpl extends Base implements SFString {
    SFStringImpl(String n, String t, int a, Backing b) { super(n, t, a, b); }
    public String getValue() { return (String) raw(); }
    public void setValue(String v) { put(v); }
  }

  static final class SFNodeImpl extends Base implements SFNode {
    SFNodeImpl(String n, String t, int a, Backing b) { super(n, t, a, b); }
    public X3DNode getValue() { return backing.node(raw()); }
    public void setValue(X3DNode v) { put(backing.ref(v)); }
  }

  /** SFVec2f, SFVec3f, SFVec4f, SFColor, SFColorRGBA, SFRotation, SFMatrix3f, SFMatrix4f. */
  static final class SFFloatsImpl extends Base
      implements SFVec2f, SFVec3f, SFVec4f, SFColor, SFColorRGBA, SFRotation, SFMatrix3f, SFMatrix4f {
    final int n;
    SFFloatsImpl(String name, String t, int a, Backing b, int n) { super(name, t, a, b); this.n = n; }
    public void getValue(float[] v) {
      List<Object> l = list();
      for (int i = 0; i < n; i++) v[i] = (float) num(l.get(i));
    }
    public void setValue(float[] v) { put(nums(v, n)); }
  }

  /** SFVec2d, SFVec3d, SFVec4d, SFMatrix3d, SFMatrix4d. */
  static final class SFDoublesImpl extends Base implements SFVec2d, SFVec3d, SFVec4d, SFMatrix3d, SFMatrix4d {
    final int n;
    SFDoublesImpl(String name, String t, int a, Backing b, int n) { super(name, t, a, b); this.n = n; }
    public void getValue(double[] v) {
      List<Object> l = list();
      for (int i = 0; i < n; i++) v[i] = num(l.get(i));
    }
    public void setValue(double[] v) { put(nums(v, n)); }
  }

  // ---- MF scalars ------------------------------------------------------------------

  static final class MFBoolImpl extends Base implements MFBool {
    MFBoolImpl(String n, String t, int a, Backing b) { super(n, t, a, b); }
    public void getValue(boolean[] v) { List<Object> l = list(); for (int i = 0; i < l.size(); i++) v[i] = Boolean.TRUE.equals(l.get(i)); }
    public boolean get1Value(int i) { return Boolean.TRUE.equals(list().get(i)); }
    public void setValue(int size, boolean[] v) { List<Object> l = new ArrayList<>(); for (int i = 0; i < size; i++) l.add(v[i]); put(l); }
    public void set1Value(int i, boolean v) { List<Object> l = list(); l.set(i, v); put(l); }
    public void append(boolean v) { List<Object> l = list(); l.add(v); put(l); }
  }

  static final class MFInt32Impl extends Base implements MFInt32 {
    MFInt32Impl(String n, String t, int a, Backing b) { super(n, t, a, b); }
    public void getValue(int[] v) { List<Object> l = list(); for (int i = 0; i < l.size(); i++) v[i] = (int) num(l.get(i)); }
    public int get1Value(int i) { return (int) num(list().get(i)); }
    public void setValue(int size, int[] v) { List<Object> l = new ArrayList<>(); for (int i = 0; i < size; i++) l.add((double) v[i]); put(l); }
    public void set1Value(int i, int v) { List<Object> l = list(); l.set(i, (double) v); put(l); }
    public void append(int v) { List<Object> l = list(); l.add((double) v); put(l); }
  }

  static final class MFFloatImpl extends Base implements MFFloat {
    MFFloatImpl(String n, String t, int a, Backing b) { super(n, t, a, b); }
    public void getValue(float[] v) { List<Object> l = list(); for (int i = 0; i < l.size(); i++) v[i] = (float) num(l.get(i)); }
    public float get1Value(int i) { return (float) num(list().get(i)); }
    public void setValue(int size, float[] v) { put(nums(v, size)); }
    public void set1Value(int i, float v) { List<Object> l = list(); l.set(i, (double) v); put(l); }
    public void append(float v) { List<Object> l = list(); l.add((double) v); put(l); }
  }

  /** MFDouble and MFTime. */
  static final class MFDoubleImpl extends Base implements MFDouble, MFTime {
    MFDoubleImpl(String n, String t, int a, Backing b) { super(n, t, a, b); }
    public void getValue(double[] v) { List<Object> l = list(); for (int i = 0; i < l.size(); i++) v[i] = num(l.get(i)); }
    public double get1Value(int i) { return num(list().get(i)); }
    public void setValue(int size, double[] v) { put(nums(v, size)); }
    public void set1Value(int i, double v) { List<Object> l = list(); l.set(i, v); put(l); }
    public void append(double v) { List<Object> l = list(); l.add(v); put(l); }
  }

  static final class MFStringImpl extends Base implements MFString {
    MFStringImpl(String n, String t, int a, Backing b) { super(n, t, a, b); }
    public void getValue(String[] v) { List<Object> l = list(); for (int i = 0; i < l.size(); i++) v[i] = (String) l.get(i); }
    public String get1Value(int i) { return (String) list().get(i); }
    public void setValue(int size, String[] v) { List<Object> l = new ArrayList<>(); for (int i = 0; i < size; i++) l.add(v[i]); put(l); }
    public void set1Value(int i, String v) { List<Object> l = list(); l.set(i, v); put(l); }
    public void append(String v) { List<Object> l = list(); l.add(v); put(l); }
  }

  static final class MFNodeImpl extends Base implements MFNode {
    MFNodeImpl(String n, String t, int a, Backing b) { super(n, t, a, b); }
    public void getValue(X3DNode[] v) { List<Object> l = list(); for (int i = 0; i < l.size(); i++) v[i] = backing.node(l.get(i)); }
    public X3DNode get1Value(int i) { return backing.node(list().get(i)); }
    public void setValue(int size, X3DNode[] v) { List<Object> l = new ArrayList<>(); for (int i = 0; i < size; i++) l.add(backing.ref(v[i])); put(l); }
    public void set1Value(int i, X3DNode v) { List<Object> l = list(); l.set(i, backing.ref(v)); put(l); }
    public void append(X3DNode v) { List<Object> l = list(); l.add(backing.ref(v)); put(l); }
  }

  // ---- MF tuples ---------------------------------------------------------------------

  /** MFVec2f, MFVec3f, MFVec4f, MFColor, MFColorRGBA, MFRotation, MFMatrix3f, MFMatrix4f. */
  static final class MFFloatsImpl extends Base
      implements MFVec2f, MFVec3f, MFVec4f, MFColor, MFColorRGBA, MFRotation, MFMatrix3f, MFMatrix4f {
    MFFloatsImpl(String n, String t, int a, Backing b) { super(n, t, a, b); }
    public void getValue(float[][] v) { List<Object> l = list(); int t = tuple(); for (int i = 0; i < l.size(); i++) v[i / t][i % t] = (float) num(l.get(i)); }
    public void getValue(float[] v) { List<Object> l = list(); for (int i = 0; i < l.size(); i++) v[i] = (float) num(l.get(i)); }
    public void get1Value(int index, float[] v) { List<Object> l = list(); int t = tuple(); for (int i = 0; i < t; i++) v[i] = (float) num(l.get(index * t + i)); }
    public void setValue(int size, float[][] v) { List<Object> l = new ArrayList<>(); for (int i = 0; i < size; i++) l.addAll(nums(v[i], tuple())); put(l); }
    public void setValue(int size, float[] v) { put(nums(v, size * tuple())); }
    public void set1Value(int index, float[] v) { List<Object> l = list(); int t = tuple(); for (int i = 0; i < t; i++) l.set(index * t + i, (double) v[i]); put(l); }
    public void append(float[] v) { List<Object> l = list(); l.addAll(nums(v, tuple())); put(l); }
  }

  /** MFVec2d, MFVec3d, MFVec4d, MFMatrix3d, MFMatrix4d. */
  static final class MFDoublesImpl extends Base implements MFVec2d, MFVec3d, MFVec4d, MFMatrix3d, MFMatrix4d {
    MFDoublesImpl(String n, String t, int a, Backing b) { super(n, t, a, b); }
    public void getValue(double[][] v) { List<Object> l = list(); int t = tuple(); for (int i = 0; i < l.size(); i++) v[i / t][i % t] = num(l.get(i)); }
    public void getValue(double[] v) { List<Object> l = list(); for (int i = 0; i < l.size(); i++) v[i] = num(l.get(i)); }
    public void get1Value(int index, double[] v) { List<Object> l = list(); int t = tuple(); for (int i = 0; i < t; i++) v[i] = num(l.get(index * t + i)); }
    public void setValue(int size, double[][] v) { List<Object> l = new ArrayList<>(); for (int i = 0; i < size; i++) l.addAll(nums(v[i], tuple())); put(l); }
    public void setValue(int size, double[] v) { put(nums(v, size * tuple())); }
    public void set1Value(int index, double[] v) { List<Object> l = list(); int t = tuple(); for (int i = 0; i < t; i++) l.set(index * t + i, v[i]); put(l); }
    public void append(double[] v) { List<Object> l = list(); l.addAll(nums(v, tuple())); put(l); }
  }

  // ---- images ------------------------------------------------------------------------

  /**
   * One SFImage: X3D packs a pixel's components into an int (intensity, intensity-alpha,
   * RGB or RGBA, high to low) and stores rows bottom to top. Its wire form is the flat list
   * width, height, components, pixels.
   */
  static final class Image {
    final int width, height, components;
    final int[] pixels;

    Image(int width, int height, int components, int[] pixels) {
      if (width < 0 || height < 0 || components < 0 || components > 4)
        throw new InvalidFieldValueException("image of " + width + "x" + height + "x" + components);
      if ((long) width * height != pixels.length)
        throw new InvalidFieldValueException(width + "x" + height + " image with " + pixels.length + " pixels");
      if (pixels.length > 0 && components == 0) throw new InvalidFieldValueException("pixels need 1 to 4 components");
      this.width = width;
      this.height = height;
      this.components = components;
      this.pixels = pixels;
    }

    static final Image EMPTY = new Image(0, 0, 0, new int[0]);

    /** The image starting at flat[at], or null when flat ends first. */
    static Image read(int[] flat, int at) {
      if (flat.length - at < 3) return null;
      long n = (long) flat[at] * flat[at + 1];
      if (flat[at] < 0 || flat[at + 1] < 0 || n > flat.length - at - 3) return null;
      int[] px = new int[(int) n];
      System.arraycopy(flat, at + 3, px, 0, px.length);
      return new Image(flat[at], flat[at + 1], flat[at + 2], px);
    }

    static Image fromWire(Object wire) {
      if (!(wire instanceof List)) return EMPTY;
      List<?> l = (List<?>) wire;
      int[] flat = new int[l.size()];
      for (int i = 0; i < flat.length; i++) flat[i] = (int) (long) num(l.get(i));
      Image img = read(flat, 0);
      return img == null ? EMPTY : img;
    }

    List<Object> toWire() {
      List<Object> l = new ArrayList<>(3 + pixels.length);
      l.add((double) width);
      l.add((double) height);
      l.add((double) components);
      for (int p : pixels) l.add((double) (p & 0xFFFFFFFFL));
      return l;
    }

    void flatten(List<Integer> out) {
      out.add(width);
      out.add(height);
      out.add(components);
      for (int p : pixels) out.add(p);
    }

    /** X3D pixel to ARGB. */
    int argb(int p) {
      switch (components) {
        case 1: { int i = p & 0xFF; return 0xFF000000 | i << 16 | i << 8 | i; }
        case 2: { int i = (p >> 8) & 0xFF; return (p & 0xFF) << 24 | i << 16 | i << 8 | i; }
        case 3: return 0xFF000000 | (p & 0xFFFFFF);
        default: return (p & 0xFF) << 24 | (p >>> 8);
      }
    }

    /** ARGB to an X3D pixel of this image's component count. */
    int pixel(int argb) {
      int a = argb >>> 24, r = (argb >> 16) & 0xFF, g = (argb >> 8) & 0xFF, b = argb & 0xFF;
      int i = (r * 299 + g * 587 + b * 114 + 500) / 1000;
      switch (components) {
        case 1: return i;
        case 2: return i << 8 | a;
        case 3: return argb & 0xFFFFFF;
        default: return (argb & 0xFFFFFF) << 8 | a;
      }
    }

    BufferedImage toBuffered() {
      BufferedImage out = new BufferedImage(Math.max(width, 1), Math.max(height, 1), BufferedImage.TYPE_INT_ARGB);
      for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++) out.setRGB(x, height - 1 - y, argb(pixels[y * width + x]));
      return out;
    }

    static int componentsOf(RenderedImage img) {
      ColorModel cm = img.getColorModel();
      return Math.min(4, cm.getNumColorComponents() + (cm.hasAlpha() ? 1 : 0));
    }

    /** The pixels of `img` in ARGB, rows top to bottom. */
    static int[] argbOf(RenderedImage img) {
      BufferedImage b = img instanceof BufferedImage ? (BufferedImage) img
          : new BufferedImage(img.getColorModel(), img.copyData(null), img.getColorModel().isAlphaPremultiplied(), null);
      int w = b.getWidth(), h = b.getHeight();
      int[] out = new int[w * h];
      if (b.getColorModel().getNumColorComponents() == 1) {
        // Gray: take the stored level, not getRGB's colour-space conversion.
        java.awt.image.Raster r = b.getRaster();
        int max = (1 << b.getColorModel().getComponentSize(0)) - 1;
        boolean alpha = b.getColorModel().hasAlpha();
        int amax = alpha ? (1 << b.getColorModel().getComponentSize(1)) - 1 : 1;
        for (int y = 0; y < h; y++)
          for (int x = 0; x < w; x++) {
            int i = r.getSample(x, y, 0) * 255 / max;
            int a = alpha ? r.getSample(x, y, 1) * 255 / amax : 255;
            out[y * w + x] = a << 24 | i << 16 | i << 8 | i;
          }
      } else {
        b.getRGB(0, 0, w, h, out, 0, w);
      }
      return out;
    }

    static Image of(RenderedImage img) {
      int w = img.getWidth(), h = img.getHeight();
      int[] argb = argbOf(img);
      Image shape = new Image(0, 0, componentsOf(img), new int[0]);
      int[] px = new int[w * h];
      for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) px[y * w + x] = shape.pixel(argb[(h - 1 - y) * w + x]);
      return new Image(w, h, shape.components, px);
    }

    /** A copy with a region of `img` written in; offsets count from the top-left corner. */
    Image withSub(RenderedImage img, int srcWidth, int srcHeight, int srcX, int srcY, int destX, int destY) {
      if (srcWidth < 0 || srcHeight < 0 || srcX < 0 || srcY < 0 || destX < 0 || destY < 0
          || srcX + srcWidth > img.getWidth() || srcY + srcHeight > img.getHeight()
          || destX + srcWidth > width || destY + srcHeight > height)
        throw new ArrayIndexOutOfBoundsException("sub-image region outside an image");
      int[] argb = argbOf(img);
      int[] px = pixels.clone();
      for (int y = 0; y < srcHeight; y++)
        for (int x = 0; x < srcWidth; x++) {
          int s = argb[(srcY + y) * img.getWidth() + srcX + x];
          px[(height - 1 - (destY + y)) * width + destX + x] = pixel(s);
        }
      return new Image(width, height, components, px);
    }
  }

  static final class SFImageImpl extends Base implements SFImage {
    SFImageImpl(String n, String t, int a, Backing b) { super(n, t, a, b); }
    Image image() { return Image.fromWire(raw()); }
    public int getWidth() { return image().width; }
    public int getHeight() { return image().height; }
    public int getComponents() { return image().components; }
    public void getPixels(int[] pixels) { Image i = image(); System.arraycopy(i.pixels, 0, pixels, 0, i.pixels.length); }
    public WritableRenderedImage getImage() { return image().toBuffered(); }
    public void setImage(RenderedImage img) { put(Image.of(img).toWire()); }
    public void setSubImage(RenderedImage img, int srcWidth, int srcHeight, int srcX, int srcY, int destX, int destY) {
      put(image().withSub(img, srcWidth, srcHeight, srcX, srcY, destX, destY).toWire());
    }
    public void setValue(int width, int height, int components, int[] pixels) {
      if ((long) width * height > pixels.length) throw new ArrayIndexOutOfBoundsException(width * height - 1);
      put(new Image(width, height, components, java.util.Arrays.copyOf(pixels, width * height)).toWire());
    }
  }

  static final class MFImageImpl extends Base implements MFImage {
    MFImageImpl(String n, String t, int a, Backing b) { super(n, t, a, b); }

    List<Image> images() {
      List<Image> out = new ArrayList<>();
      for (Object o : list()) out.add(Image.fromWire(o));
      return out;
    }

    void putImages(List<Image> images) {
      List<Object> l = new ArrayList<>();
      for (Image i : images) l.add(i.toWire());
      put(l);
    }

    int[] flat() {
      List<Integer> l = new ArrayList<>();
      for (Image i : images()) i.flatten(l);
      int[] out = new int[l.size()];
      for (int i = 0; i < out.length; i++) out[i] = l.get(i);
      return out;
    }

    /** Splits the flat form into whole images; a flat edit must leave whole images. */
    void putFlat(int[] flat) {
      List<Image> images = new ArrayList<>();
      int at = 0;
      while (at < flat.length) {
        Image i = Image.read(flat, at);
        if (i == null) throw new InvalidFieldValueException("the flat MFImage value ends inside an image");
        images.add(i);
        at += 3 + i.pixels.length;
      }
      putImages(images);
    }

    Image at(int i) {
      List<Image> l = images();
      if (i < 0 || i >= l.size()) throw new ArrayIndexOutOfBoundsException(i);
      return l.get(i);
    }

    void replace(int index, Image img) {
      List<Image> l = images();
      if (index < 0 || index >= l.size()) throw new ArrayIndexOutOfBoundsException(index);
      l.set(index, img);
      putImages(l);
    }

    public int getWidth(int i) { return at(i).width; }
    public int getHeight(int i) { return at(i).height; }
    public int getComponents(int i) { return at(i).components; }
    public void getPixels(int i, int[] pixels) { Image img = at(i); System.arraycopy(img.pixels, 0, pixels, 0, img.pixels.length); }
    public WritableRenderedImage getImage(int i) { return at(i).toBuffered(); }
    public void setImage(int i, RenderedImage img) { replace(i, Image.of(img)); }
    public void setImage(RenderedImage[] imgs) {
      List<Image> l = new ArrayList<>();
      for (RenderedImage r : imgs) l.add(Image.of(r));
      putImages(l);
    }
    public void setSubImage(int i, RenderedImage img, int srcWidth, int srcHeight, int srcX, int srcY, int destX, int destY) {
      replace(i, at(i).withSub(img, srcWidth, srcHeight, srcX, srcY, destX, destY));
    }
    public void set1Value(int i, int width, int height, int components, int[] pixels) {
      if ((long) width * height > pixels.length) throw new ArrayIndexOutOfBoundsException(width * height - 1);
      replace(i, new Image(width, height, components, java.util.Arrays.copyOf(pixels, width * height)));
    }
    public int flatSize() { return flat().length; }
    public void getValue(int[] value) { int[] f = flat(); System.arraycopy(f, 0, value, 0, f.length); }
    public void setValue(int numValues, int[] value) { putFlat(java.util.Arrays.copyOf(value, numValues)); }
    public void set1Value(int index, int value) {
      int[] f = flat();
      if (index < 0 || index >= f.length) throw new ArrayIndexOutOfBoundsException(index);
      f[index] = value;
      putFlat(f);
    }
    public void append(int value) {
      int[] f = java.util.Arrays.copyOf(flat(), flat().length + 1);
      f[f.length - 1] = value;
      putFlat(f);
    }
    public void insertValue(int index, int value) {
      int[] f = flat();
      if (index < 0 || index > f.length) throw new ArrayIndexOutOfBoundsException(index);
      int[] g = new int[f.length + 1];
      System.arraycopy(f, 0, g, 0, index);
      g[index] = value;
      System.arraycopy(f, index, g, index + 1, f.length - index);
      putFlat(g);
    }
    public void removeValue(int index) {
      int[] f = flat();
      if (index < 0 || index >= f.length) throw new ArrayIndexOutOfBoundsException(index);
      int[] g = new int[f.length - 1];
      System.arraycopy(f, 0, g, 0, index);
      System.arraycopy(f, index + 1, g, index, f.length - index - 1);
      putFlat(g);
    }
  }

  /** A typed field of wire type `type`. */
  static Base make(String name, String type, int access, Backing b) {
    switch (type) {
      case "SFBool": return new SFBoolImpl(name, type, access, b);
      case "SFInt32": return new SFInt32Impl(name, type, access, b);
      case "SFFloat": return new SFFloatImpl(name, type, access, b);
      case "SFDouble": case "SFTime": return new SFDoubleImpl(name, type, access, b);
      case "SFString": return new SFStringImpl(name, type, access, b);
      case "SFNode": return new SFNodeImpl(name, type, access, b);
      case "SFVec2f": return new SFFloatsImpl(name, type, access, b, 2);
      case "SFVec3f": case "SFColor": return new SFFloatsImpl(name, type, access, b, 3);
      case "SFVec4f": case "SFColorRGBA": case "SFRotation": return new SFFloatsImpl(name, type, access, b, 4);
      case "SFVec2d": return new SFDoublesImpl(name, type, access, b, 2);
      case "SFVec3d": return new SFDoublesImpl(name, type, access, b, 3);
      case "SFVec4d": return new SFDoublesImpl(name, type, access, b, 4);
      case "SFMatrix3f": return new SFFloatsImpl(name, type, access, b, 9);
      case "SFMatrix4f": return new SFFloatsImpl(name, type, access, b, 16);
      case "SFMatrix3d": return new SFDoublesImpl(name, type, access, b, 9);
      case "SFMatrix4d": return new SFDoublesImpl(name, type, access, b, 16);
      case "SFImage": return new SFImageImpl(name, type, access, b);
      case "MFImage": return new MFImageImpl(name, type, access, b);
      case "MFBool": return new MFBoolImpl(name, type, access, b);
      case "MFInt32": return new MFInt32Impl(name, type, access, b);
      case "MFFloat": return new MFFloatImpl(name, type, access, b);
      case "MFDouble": case "MFTime": return new MFDoubleImpl(name, type, access, b);
      case "MFString": return new MFStringImpl(name, type, access, b);
      case "MFNode": return new MFNodeImpl(name, type, access, b);
      case "MFVec2f": case "MFVec3f": case "MFVec4f": case "MFColor": case "MFColorRGBA": case "MFRotation":
      case "MFMatrix3f": case "MFMatrix4f":
        return new MFFloatsImpl(name, type, access, b);
      case "MFVec2d": case "MFVec3d": case "MFVec4d": case "MFMatrix3d": case "MFMatrix4d":
        return new MFDoublesImpl(name, type, access, b);
      default: throw new InvalidFieldException("unknown field type " + type);
    }
  }

  static int access(String a) {
    switch (a) {
      case "inputOnly": return X3DFieldTypes.INPUT_ONLY;
      case "outputOnly": return X3DFieldTypes.OUTPUT_ONLY;
      case "inputOutput": return X3DFieldTypes.INPUT_OUTPUT;
      default: return X3DFieldTypes.INITIALIZE_ONLY;
    }
  }

  /** A node reference value, or null. */
  @SuppressWarnings("unchecked")
  static String refHandle(Object wire) {
    return wire instanceof Map ? (String) ((Map<String, Object>) wire).get("$ref") : null;
  }
}
