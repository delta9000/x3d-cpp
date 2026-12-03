---
title: Add a behavior System
summary: Subclass sdk::System to run your own per-tick logic and write fields the extractor can see.
tags: [how-to, execution, embedding]
updated: 2026-12-02
related:
  - ../reference/subsystems/execution-context.md
  - ../reference/native-host-contract.md
---

# Add a behavior System

Add a `System` that rotates a transform each tick. Start with a context and
extractor for a scene containing a `Transform` named `Spinner` with a
renderable child. [Drive the context and extractor directly](use-the-low-level-api.md)

The complete program is `examples/03_attach_behavior_tick.cpp`.

## 1. Subclass `sdk::System`

```cpp
#include "x3d/sdk.hpp"
#include <any>
#include <iostream>
#include <memory>

namespace sdk = x3d::sdk;

class Spinner : public sdk::System {
public:
  explicit Spinner(double radiansPerSecond) : rate_(radiansPerSecond) {}

  void attach(sdk::X3DNode *node, sdk::X3DExecutionContext &) override {
    target_ = node;
  }

  void update(double now, sdk::X3DExecutionContext &ctx) override {
    if (!target_) return;
    const float angle = static_cast<float>(now * rate_);
    const sdk::FieldWriteResult r = ctx.writeField(
        target_, "rotation", std::any(x3d::core::SFRotation{0, 1, 0, angle}));
    if (r != sdk::FieldWriteResult::Ok) {
      std::cerr << "Spinner: " << sdk::fieldWriteResultName(r) << '\n';
      target_ = nullptr;
    }
  }

private:
  sdk::X3DNode *target_ = nullptr;
  double rate_;
};
```

## 2. Write through the context

Use `ctx.writeField(node, "field", value)` inside `update` so the context
marks the rotation dirty for extraction.

Check the `FieldWriteResult` and use `sdk::fieldWriteResultName(r)` to report
a failed write. An input filter rejection returns `Filtered`, an outputOnly
field returns `NotWritable`, and a value of the wrong type returns
`TypeMismatch`. To produce an outputOnly value from your System, call
`ctx.postOutputEvent(node, "field", value)`.

## 3. Register it and attach the node

```cpp
auto node = doc.scene.resolve("Spinner");
if (!node) {
  std::cerr << "DEF 'Spinner' not found\n";
  return 1;
}
auto spinner = std::make_shared<Spinner>(1.5708);             // 90 degrees/s
ctx.addSystem(spinner);
spinner->attach(node.get(), ctx);
```

With a `RuntimeSession`, use `session->context()` and `session->scene()` in
place of `ctx` and `doc.scene`.

## 4. Tick

Take a full snapshot before entering the frame loop. Then tick the context
and read the delta each frame:

```cpp
ctx.tick(t);
sdk::RenderDelta d = ex.delta();
```

Check that `d.updatedTransform` contains the spun placement after a tick.

## Things to watch

- Settlement can call `update` more than once in a tick. If your System
  consumes a queue of host commands, drain it once.

The full mutation rules are in the
[native host contract](../reference/native-host-contract.md#mutation); the
context API is in
[Execution context](../reference/subsystems/execution-context.md).
