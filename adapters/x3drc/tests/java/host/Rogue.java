import java.io.FileDescriptor;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import org.web3d.x3d.sai.*;

/**
 * Misbehaves on the wire from inside a handler, by mode: "stray" sends a sai.setField for a
 * call that has finished; "garbage" writes a line that is not JSON; "flood" keeps sending
 * requests without reading replies; "thread" calls the Browser from another thread; "numbers"
 * sends ids, call ids and watch ids no integer type holds.
 */
public class Rogue extends Base {
  private volatile String threadResult = "none";

  public void initialize() {
    String mode = this.<SFString>field("mode").getValue();
    on("set_in", e -> {
      // Not closed: closing it would close the host's stdout.
      FileOutputStream raw = new FileOutputStream(FileDescriptor.out);
      try {
        switch (mode) {
          case "stray":
            raw.write(("{\"jsonrpc\":\"2.0\",\"id\":999999,\"method\":\"sai.setField\",\"params\":{\"script\":\"s-1\","
                + "\"call\":1,\"at\":\"Target\",\"field\":\"translation\",\"value\":[9,9,9]}}\n").getBytes(StandardCharsets.UTF_8));
            break;
          case "numbers":
            raw.write(("{\"jsonrpc\":\"2.0\",\"id\":1e300,\"method\":\"sai.print\",\"params\":{\"script\":\"s-1\","
                + "\"call\":-1e300,\"message\":\"x\"}}\n"
                + "{\"jsonrpc\":\"2.0\",\"id\":-1e999,\"method\":\"sai.unwatch\",\"params\":{\"script\":\"s-1\","
                + "\"call\":1.5,\"watch\":-1e300}}\n"
                + "{\"jsonrpc\":\"2.0\",\"id\":1e999,\"result\":{}}\n").getBytes(StandardCharsets.UTF_8));
            break;
          case "garbage":
            raw.write("this is not json\n".getBytes(StandardCharsets.UTF_8));
            break;
          case "flood":
            byte[] req = ("{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"sai.print\",\"params\":{\"script\":\"s-1\","
                + "\"call\":2,\"message\":\"" + "x".repeat(4000) + "\"}}\n").getBytes(StandardCharsets.UTF_8);
            while (true) raw.write(req);
          case "thread":
            Thread t = new Thread(() -> {
              try {
                browser.print("from another thread");
                threadResult = "ok";
              } catch (X3DException x) {
                threadResult = x.getClass().getSimpleName();
              }
            });
            t.start();
            t.join();
            this.<SFString>field("status").setValue(threadResult);
            break;
          default:
            break;
        }
      } catch (IOException | InterruptedException x) {
        throw new RuntimeException(x);
      }
      this.<SFVec3f>field("out").setValue(new float[] {1, 1, 1});
    });
  }
}
