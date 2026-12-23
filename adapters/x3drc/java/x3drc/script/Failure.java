package x3drc.script;

import java.lang.reflect.InvocationTargetException;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/** Turns what a Script threw into the one line the runtime logs. */
final class Failure {
  private Failure() {}

  /** Script frames named per exception, exceptions followed per chain of causes, characters per message. */
  private static final int MAX_FRAMES = 4, MAX_CAUSES = 5, MAX_TEXT = 2000;

  private static final Pattern FIELD_CAST =
      Pattern.compile("class x3drc\\.script\\.Fields\\$\\S+ cannot be cast to class org\\.web3d\\.x3d\\.sai\\.(\\w+) .*");

  /** The exception, where in the Script's own code it came from, and its causes. */
  static String describe(Throwable t) {
    StringBuilder out = new StringBuilder();
    for (int n = 0; t != null && n < MAX_CAUSES; n++) {
      Throwable cause = cause(t);
      // Reflection's wrapper around what a constructor threw says nothing itself.
      if (!(t instanceof InvocationTargetException) || cause == null) {
        if (out.length() > 0) out.append("; caused by ");
        String text = text(t);
        out.append(text, 0, Math.min(text.length(), MAX_TEXT));
        frames(t, out);
      }
      t = cause;
    }
    return out.toString();
  }

  // A Script's own exception class may override any of these methods, and they may fail.

  private static Throwable cause(Throwable t) {
    try {
      return t.getCause();
    } catch (RuntimeException | Error broken) {
      return null;
    }
  }

  private static String text(Throwable t) {
    try {
      if (t instanceof ClassCastException && t.getMessage() != null) {
        Matcher m = FIELD_CAST.matcher(t.getMessage());
        if (m.matches()) return "java.lang.ClassCastException: the field is not an " + m.group(1);
      }
      if (t instanceof UnsupportedClassVersionError)
        return t + "; compile the Script with javac --release " + Runtime.version().feature() + " or lower";
      return String.valueOf(t.toString());
    } catch (RuntimeException | Error broken) {
      return t.getClass().getName();
    }
  }

  private static void frames(Throwable t, StringBuilder out) {
    int n = 0;
    StackTraceElement[] trace;
    try {
      trace = t.getStackTrace();
    } catch (RuntimeException | Error broken) {
      return;
    }
    if (trace == null) return;
    for (StackTraceElement f : trace) {
      String c = f.getClassName();
      if (c.startsWith("x3drc.script.") || c.startsWith("org.web3d.x3d.sai.") || c.startsWith("java.")
          || c.startsWith("javax.") || c.startsWith("jdk.") || c.startsWith("sun.")) continue;
      if (n == MAX_FRAMES) break;
      out.append(n++ == 0 ? " at " : ", ").append(c).append('.').append(f.getMethodName()).append('(')
          .append(f.getFileName() == null ? "no source name" : f.getFileName());
      if (f.getLineNumber() > 0) out.append(':').append(f.getLineNumber());
      out.append(')');
    }
  }
}
