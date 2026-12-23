---
title: Run Java Scripts
summary: Build the Java Script host and run Script nodes written in Java with x3d sim, x3drc-serve or your own host.
tags: [how-to, script, java, x3drc]
updated: 2026-12-21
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
```

The build writes `build/x3drc-script-host.jar`, and both executables use that path. Installed, they
use `share/x3d_cpp/x3drc-script-host.jar` under the prefix.
`-DX3D_CPP_X3DRC_REQUIRE_JAVA=ON` makes a missing JDK a configure error. At run time `java` comes
from `$JAVA_HOME/bin`, else from `PATH`.

## Write the Script

Implement `org.web3d.x3d.sai.X3DScriptImplementation` and compile against the host jar. The
host's API is listed under [Java API](../explanation/external-script-hosts.md#java-api).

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

```sh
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

Without `--java`, the same command prints `10 0 0` from the ECMAScript entry.

| Option (`x3d sim`, `x3drc-serve`) | Effect |
|---|---|
| `--java` | Adds the Java engine next to ECMAScript |
| `--java-classpath CP` | Appends `CP` (directories and jars, `:`-separated) to the host's classpath for `java:` entries; implies `--java` |

A Java Script runs with the full rights of the JVM process: it can read and write files, open
network connections and start programs, as any Java program run by the same user. Pass `--java`
only for scenes whose Java classes you trust. Url files resolve against the scene's directory and stay inside it. `x3drc-serve` reads Script
url files only under `--java`; X3DRC clients cannot change a Script's url below the admin role.
The host's own messages (a class that fails to load, a host that exits) go to stderr. A class file
that is not there is skipped without a message when a later entry loads.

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
