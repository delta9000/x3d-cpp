---
title: Run Java Scripts
summary: Build the Java Script host and run Script nodes written in Java with x3d sim, x3drc-serve or your own host.
tags: [how-to, script, java, x3drc]
updated: 2026-12-23
related:
  - ../explanation/external-script-hosts.md
  - ../reference/subsystems/system-script.md
  - x3drc-serve-a-scene.md
  - ../reference/x3drc-serve.md
---

# Run Java Scripts

A Script whose url names a Java class runs in a separate JVM. `x3d sim` and `x3drc-serve` start
one when given `--java`; without it, and wherever no JVM starts, the Script runs the next entry
of its url. How the host works is in [External Script hosts](../explanation/external-script-hosts.md).

## Build with the Java host

The host is built when X3DRC is on and CMake finds a JDK 17 or newer (`JAVA_HOME` or `PATH`).
The `dev`, `ci` and `install` presets turn X3DRC on.

```sh
cmake --preset dev
cmake --build build --target x3d_cli x3drc_serve
cmake --build build --target x3drc_java_docs    # the API pages, build/x3drc-javadoc/index.html
```

The build writes `build/x3drc-script-host.jar`, and both executables use that path. Installed, they
use `share/x3d_cpp/x3drc-script-host.jar` under the prefix.
`-DX3D_CPP_X3DRC_REQUIRE_JAVA=ON` makes a missing JDK a configure error. At run time `java` comes
from `$JAVA_HOME/bin`, else from `PATH`.

## Write the Script

With an installed x3d-cpp, compile against `share/x3d_cpp/x3drc-script-host.jar` under the prefix.

Implement `org.web3d.x3d.sai.X3DScriptImplementation` in a public class with a public
no-argument constructor, and compile it against the host jar. Save this as `Bump.java`:

```java
import java.util.Map;
import org.web3d.x3d.sai.*;

public class Bump implements X3DScriptImplementation, X3DFieldEventListener {
  private Map<String, X3DField> fields;
  public void setBrowser(Browser browser) {}
  public void setFields(X3DScriptNode self, Map<String, X3DField> fields) { this.fields = fields; }
  public void initialize() { fields.get("set_fraction").addX3DEventListener(this); }
  public void readableFieldChanged(X3DFieldEvent event) {
    ((SFVec3f) fields.get("out")).setValue(new float[] {1, 0, 0});
  }
  public void eventsProcessed() {}
  public void shutdown() {}
}
```

`initialize` adds a listener to each input; an event calls `readableFieldChanged`, and a value
written to an output leaves in the same tick. Cast a field to the interface of its type. The API
pages document every method, and [Java API](../explanation/external-script-hosts.md#java-api) lists
what this host provides.

```sh
mkdir -p scenes
javac --release 17 -cp build/x3drc-script-host.jar -d scenes Bump.java
```

List the class in the Script's url, before any fallback. Save this scene as `scenes/world.x3d`,
beside `Bump.class`:

```xml
<X3D profile='Immersive' version='4.0'>
  <Scene>
    <TimeSensor DEF='T' loop='true'/>
    <Script DEF='S' url='"Bump.class" "ecmascript:function set_fraction(f, t) { out = new SFVec3f(10, 0, 0); }"'>
      <field name='set_fraction' type='SFFloat' accessType='inputOnly'/>
      <field name='out' type='SFVec3f' accessType='outputOnly'/>
    </Script>
    <Transform DEF='Out'><Shape><Box/></Shape></Transform>
    <ROUTE fromNode='T' fromField='fraction_changed' toNode='S' toField='set_fraction'/>
    <ROUTE fromNode='S' fromField='out' toNode='Out' toField='translation'/>
  </Scene>
</X3D>
```

| url entry | Loads |
|---|---|
| `Bump.class`, `pkg/Bump.class` | The class file next to the scene; classes it uses are read from the same directory tree |
| `java:pkg.Bump` | A class on the host's classpath (`--java-classpath`) |
| `.jar` | Not loaded; the next entry is tried |

## Run it

```sh
build/x3d sim scenes/world.x3d --java --ticks 2 --watch Out.translation
```

```text
tick 0 (t=0.0000):
  Out.translation = 1 0 0
```

Without `--java`, the same command prints `10 0 0` from the ECMAScript entry. After an edit, run
`javac` again; the class is read each time the scene loads.

| Option (`x3d sim`, `x3drc-serve`) | Effect |
|---|---|
| `--java` | Adds the Java engine next to ECMAScript |
| `--java-classpath CP` | Appends `CP` (directories and jars, `:`-separated) to the host's classpath for `java:` entries; implies `--java` |

`x3d run` and the C ABI have no Java engine.

A Java Script runs with the full rights of the JVM process: it can read and write files, open
network connections and start programs, as any Java program run by the same user. Pass `--java`
only for scenes whose Java classes you trust. Url files resolve against the scene's directory and stay
inside it. `x3drc-serve` reads Script url files only under `--java`; X3DRC clients cannot change a
Script's url below the admin role.

## Change the rest of the scene

`examples/java_script/` has a Script that makes nodes and adds them to a Transform. It shows
`createNode`, writes to other nodes, a `directOutput='true'` Script and `Browser.println`:

```sh
cp -r examples/java_script tower
javac --release 17 -cp build/x3drc-script-host.jar -d tower tower/BoxTower.java
build/x3d sim tower/world.x3d --java --fps 1 --ticks 4 --watch Label.string
```

```text
script Builder (tick 0): box 1 at 0.0
script Builder (tick 1): box 2 at 1.0
script Builder (tick 2): box 3 at 2.0
tick 0 (t=0.0000):
  Label.string = "boxes: 1"
tick 1 (t=1.0000):
  Label.string = "boxes: 2"
tick 2 (t=2.0000):
  Label.string = "boxes: 3"
```

## When a Script does not run

Messages go to stderr with the Script's DEF name. An exception is logged with its source line and
its causes, and the Script keeps getting events:

```text
note: java: script S script.initialize: java.lang.IllegalStateException: boom at Bump.initialize(Bump.java:8)
```

| Message | What to do |
|---|---|
| `Bump.class (no engine in this host runs it)` | Pass `--java`. For a `.jar` entry, name a class with `java:pkg.Bump` and put the jar on `--java-classpath` |
| `no entry could be loaded: Bump.class` | The class file is not beside the scene, or an earlier line says why it failed. A missing file is skipped without a message when a later entry loads |
| `no class pkg.Bump on the host's classpath` | Add its directory or jar with `--java-classpath`, or name the file: `pkg/Bump.class` |
| `does not implement X3DScriptImplementation`, `must be a public, non-abstract class…` | Change the class as the message says |
| `compile the Script with javac --release N or lower` | The class is newer than the JVM that runs it |
| `NullPointerException … "java.util.Map.get(Object)" is null` | The scene's Script declares no field of that name |
| `ClassCastException: the field is not an SFVec3d` | Cast to the interface of the type the scene declares |
| `Script directOutput=FALSE forbids …` | Set `directOutput='true'` on the Script |
| `InvalidOperationTimingException` | Call the SAI only from the methods the host calls, on their thread |
| `script host exited with status 127` | No `java` was found; set `JAVA_HOME` or put it on `PATH` |
| `this x3d was built without the Java Script host` | Install a JDK 17 or newer, then configure and build again |

## Use it from your own host

Add a `ProxyScriptEngine` to the `ScriptSystem` with `addEngine`, before enrolling Scripts, and
give it the same resolver:

```cpp
#include "x3drc/script_host.hpp"

x3d::x3drc::ScriptHostOptions host;
host.command = x3d::x3drc::javaHostCommand("/path/to/x3drc-script-host.jar");
host.scene = &session->scene();
host.resolver = resolver;  // the ScriptSystem's
scripts->addEngine(std::make_shared<x3d::x3drc::ProxyScriptEngine>(host));
```

Link the `x3drc` target. [Engine selection](../reference/subsystems/system-script.md#engine-selection)
describes how each Script picks its engine.
