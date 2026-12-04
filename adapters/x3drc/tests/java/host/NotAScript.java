/** Not a Script: if the host ever initialized it, the JVM would exit. */
public class NotAScript {
  static {
    Runtime.getRuntime().halt(9);
  }
}
