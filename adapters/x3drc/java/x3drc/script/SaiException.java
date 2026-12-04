package x3drc.script;

/** A nested sai.* request the runtime refused; kind is the X3DRC error kind ("denied", ...). */
public class SaiException extends RuntimeException {
  public final int code;
  public final String kind;

  public SaiException(int code, String kind, String message) {
    super(message);
    this.code = code;
    this.kind = kind;
  }
}
