package x3drc.script;

/** A Script class the host cannot run; the message says what to change. */
final class LoadFailure extends Exception {
  private static final long serialVersionUID = 1;

  LoadFailure(String message) { super(message); }

  /** The message alone: the exception's class would tell a Script author nothing. */
  @Override public String toString() { return getMessage(); }
}
