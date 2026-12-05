package x3drc.script;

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
      return v instanceof List ? new ArrayList<>((List<Object>) v) : new ArrayList<>();
    }

    @Override public X3DFieldDefinition getDefinition() { return this; }

    @Override public String getName() { return name; }

    @Override public int getAccessType() { return access; }

    @Override public int getFieldType() {
      try {
        return X3DFieldTypes.class.getField(type.toUpperCase()).getInt(null);
      } catch (ReflectiveOperationException e) {
        return X3DFieldTypes.UNKNOWN;
      }
    }

    @Override public String getFieldTypeString() { return type; }

    /** inputOnly fields hold no value; a Script reads its own initializeOnly fields only. */
    @Override public boolean isReadable() {
      if (access == X3DFieldTypes.INPUT_ONLY) return false;
      return access != X3DFieldTypes.INITIALIZE_ONLY || backing.local();
    }

    @Override public boolean isWritable() {
      return access == X3DFieldTypes.OUTPUT_ONLY || access == X3DFieldTypes.INPUT_OUTPUT;
    }

    @Override public void addX3DEventListener(X3DFieldEventListener l) {
      if (!backing.local()) throw new NotSupportedException("listeners only on the Script's own fields");
      listeners.add(l);
    }

    @Override public void removeX3DEventListener(X3DFieldEventListener l) { listeners.remove(l); }

    @Override public Object getUserData() { return userData; }

    @Override public void setUserData(Object data) { userData = data; }

    /** Elements per MF entry for tuple types, 1 otherwise. */
    int tuple() {
      switch (type.substring(2)) {
        case "Vec2f": case "Vec2d": return 2;
        case "Vec3f": case "Vec3d": case "Color": return 3;
        case "Vec4f": case "Vec4d": case "ColorRGBA": case "Rotation": return 4;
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

  /** SFVec2f, SFVec3f, SFVec4f, SFColor, SFColorRGBA, SFRotation. */
  static final class SFFloatsImpl extends Base
      implements SFVec2f, SFVec3f, SFVec4f, SFColor, SFColorRGBA, SFRotation {
    final int n;
    SFFloatsImpl(String name, String t, int a, Backing b, int n) { super(name, t, a, b); this.n = n; }
    public void getValue(float[] v) {
      List<Object> l = list();
      for (int i = 0; i < n; i++) v[i] = (float) num(l.get(i));
    }
    public void setValue(float[] v) { put(nums(v, n)); }
  }

  /** SFVec2d, SFVec3d, SFVec4d. */
  static final class SFDoublesImpl extends Base implements SFVec2d, SFVec3d, SFVec4d {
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

  /** MFVec2f, MFVec3f, MFColor, MFColorRGBA, MFRotation. */
  static final class MFFloatsImpl extends Base implements MFVec2f, MFVec3f, MFColor, MFColorRGBA, MFRotation {
    MFFloatsImpl(String n, String t, int a, Backing b) { super(n, t, a, b); }
    public void getValue(float[][] v) { List<Object> l = list(); int t = tuple(); for (int i = 0; i < l.size(); i++) v[i / t][i % t] = (float) num(l.get(i)); }
    public void getValue(float[] v) { List<Object> l = list(); for (int i = 0; i < l.size(); i++) v[i] = (float) num(l.get(i)); }
    public void get1Value(int index, float[] v) { List<Object> l = list(); int t = tuple(); for (int i = 0; i < t; i++) v[i] = (float) num(l.get(index * t + i)); }
    public void setValue(int size, float[][] v) { List<Object> l = new ArrayList<>(); for (int i = 0; i < size; i++) l.addAll(nums(v[i], tuple())); put(l); }
    public void setValue(int size, float[] v) { put(nums(v, size * tuple())); }
    public void set1Value(int index, float[] v) { List<Object> l = list(); int t = tuple(); for (int i = 0; i < t; i++) l.set(index * t + i, (double) v[i]); put(l); }
    public void append(float[] v) { List<Object> l = list(); l.addAll(nums(v, tuple())); put(l); }
  }

  /** MFVec2d, MFVec3d. */
  static final class MFDoublesImpl extends Base implements MFVec2d, MFVec3d {
    MFDoublesImpl(String n, String t, int a, Backing b) { super(n, t, a, b); }
    public void getValue(double[][] v) { List<Object> l = list(); int t = tuple(); for (int i = 0; i < l.size(); i++) v[i / t][i % t] = num(l.get(i)); }
    public void getValue(double[] v) { List<Object> l = list(); for (int i = 0; i < l.size(); i++) v[i] = num(l.get(i)); }
    public void get1Value(int index, double[] v) { List<Object> l = list(); int t = tuple(); for (int i = 0; i < t; i++) v[i] = num(l.get(index * t + i)); }
    public void setValue(int size, double[][] v) { List<Object> l = new ArrayList<>(); for (int i = 0; i < size; i++) l.addAll(nums(v[i], tuple())); put(l); }
    public void setValue(int size, double[] v) { put(nums(v, size * tuple())); }
    public void set1Value(int index, double[] v) { List<Object> l = list(); int t = tuple(); for (int i = 0; i < t; i++) l.set(index * t + i, v[i]); put(l); }
    public void append(double[] v) { List<Object> l = list(); l.addAll(nums(v, tuple())); put(l); }
  }

  /** A typed field of wire type `type`; types without a class here get a plain X3DField. */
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
      case "MFBool": return new MFBoolImpl(name, type, access, b);
      case "MFInt32": return new MFInt32Impl(name, type, access, b);
      case "MFFloat": return new MFFloatImpl(name, type, access, b);
      case "MFDouble": case "MFTime": return new MFDoubleImpl(name, type, access, b);
      case "MFString": return new MFStringImpl(name, type, access, b);
      case "MFNode": return new MFNodeImpl(name, type, access, b);
      case "MFVec2f": case "MFVec3f": case "MFColor": case "MFColorRGBA": case "MFRotation":
        return new MFFloatsImpl(name, type, access, b);
      case "MFVec2d": case "MFVec3d": return new MFDoublesImpl(name, type, access, b);
      default: return new Base(name, type, access, b) {};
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
