---
title: Run Scripts in your host
summary: Give a session the QuickJS engine so the Script nodes of a scene run.
tags: [how-to, script, ecmascript, embedding]
updated: 2026-12-23
related:
  - supply-resources.md
  - run-java-scripts.md
  - ../reference/runtime-session.md
  - ../reference/subsystems/system-script.md
  - ../reference/script-api.md
---

# Run Scripts in your host

Script nodes stay inert until the session has an engine. You need a C++20 compiler, CMake 3.21 or later, Ninja and an x3d-cpp checkout.

## 1. Link the engine

In a new directory outside the checkout, save this as `CMakeLists.txt`, with
the path of your checkout. The bundled QuickJS engine is built by default:

```cmake
cmake_minimum_required(VERSION 3.21)
project(script_host LANGUAGES CXX)

add_subdirectory(/path/to/x3d-cpp x3d_cpp EXCLUDE_FROM_ALL)
add_executable(script_host main.cpp)
target_link_libraries(script_host PRIVATE x3d_cpp::sdk x3d_cpp::quickjs)
```

## 2. Give it to the session

Save this as `main.cpp`:

```cpp
#include "x3d/sdk.hpp"
#include "QuickJsBackend.hpp"
#include <iostream>
#include <memory>

namespace sdk = x3d::sdk;

int main() {
  auto doc = sdk::parseDocument(R"(
    <X3D profile="Immersive" version="4.0"><Scene>
      <Script DEF="Reporter"><![CDATA[
        function initialize() { Browser.print("script initialized\n"); }
        function prepareEvents() { Browser.print("script tick\n"); }
      ]]></Script>
    </Scene></X3D>)");
  sdk::SessionOptions options;
  options.scripts.engines.push_back(std::make_shared<x3d::runtime::QuickJsBackend>());
  options.scripts.browserName = "script-host";
  auto session = sdk::RuntimeSession::create(std::move(doc), std::move(options));
  const auto &scripts = session->scripts();
  auto reporter = session->scene().resolve("Reporter");
  auto *script = dynamic_cast<x3d::nodes::Script *>(reporter.get());
  if (!script || scripts->handleFor(script) == sdk::kInvalidScriptHandle) {
    std::cerr << "script failed to load\n";
    return 1;
  }
  session->tick(0.0);
  std::cout << scripts->saiFor(script)->log();
}
```

## 3. Build and run

The first build compiles the SDK and takes several minutes.

```sh
cmake -S . -B build -G Ninja
cmake --build build
./build/script_host
```

```text
script initialized
script tick
```

## Configure it

| To | Do |
|---|---|
| Fetch Script files named in `url` | Set `options.scripts.resolver`. When it is null the session's asset resolvers serve them |
| Allow `Browser.createX3DFromString` | Set `options.scripts.sceneFactory` |
| Change the heap or output limits | Build your own `sdk::ScriptSystem`, call `setResourceLimits` before enrolling any Script, and register it with `ScriptSystem::attachTo(system, scene(), context())` |

## Related

- [Scripts in a session](../reference/runtime-session.md#scripts-in-a-session):
  every `ScriptOptions` member
- [Script execution](../reference/subsystems/system-script.md#limits): call
  budget, heap and quota defaults
- [Script ECMAScript API](../reference/script-api.md): what script code can call
- [Run Java Scripts](run-java-scripts.md)
- [Supply resources through the seams](supply-resources.md)
