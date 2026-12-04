package util;

/** A helper class in another package than the Script. */
public final class Vec {
  private Vec() {}

  public static float[] scale(float[] v, float s) { return new float[] {v[0] * s, v[1] * s, v[2] * s}; }
}
