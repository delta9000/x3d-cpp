---
title: Use a real font
summary: Lay out Text nodes with the metrics of a TrueType font instead of fixed-pitch cells.
tags: [how-to, fonts, text, embedding]
updated: 2026-12-23
related:
  - supply-resources.md
  - ../reference/subsystems/system-font-metrics.md
  - ../reference/subsystems/extract-text.md
---

# Use a real font

You need a C++20 compiler, CMake 3.21 or later, Ninja and an x3d-cpp checkout.
The font backend is a source-tree target, so your host adds the checkout to its
build.

## 1. Link the font backend

In a new directory outside the checkout, save this as `CMakeLists.txt`, with
the path of your checkout:

```cmake
cmake_minimum_required(VERSION 3.21)
project(font_host LANGUAGES CXX)

set(X3D_CPP_BUILD_STBTT ON)
add_subdirectory(/path/to/x3d-cpp x3d_cpp EXCLUDE_FROM_ALL)
add_executable(font_host main.cpp)
target_link_libraries(font_host PRIVATE x3d_cpp::sdk x3d_stbtt)
```

## 2. Pass the metrics to the session

Save this as `main.cpp`. It maps the scene's `SANS` family to a font file and
passes the metrics through `SessionOptions::meshOptions`:

```cpp
#include "x3d/sdk.hpp"
#include "StbttFontMetrics.hpp"
#include <iostream>

namespace sdk = x3d::sdk;

int main(int argc, char **argv) {
  if (argc != 2) {
    std::cerr << "usage: font_host /path/to/font.ttf\n";
    return 1;
  }
  auto metrics = x3d::runtime::io::stbtt::makeStbttFontMetrics(
      {{"SANS", argv[1]}});
  if (!metrics({"SANS", "PLAIN", 'A'}).ready()) {
    std::cerr << "font or glyph unavailable\n";
    return 1;
  }

  sdk::SessionOptions options;
  options.meshOptions.fontMetrics = metrics;
  auto doc = sdk::parseDocument(R"(
    <X3D profile="Immersive" version="4.0"><Scene><Shape>
      <Text string='"Wi"'><FontStyle family='"SANS"' style="PLAIN"/></Text>
    </Shape></Scene></X3D>)");
  auto session = sdk::RuntimeSession::create(std::move(doc), options);
  auto snapshot = session->fullSnapshot();
  std::cout << "glyph ready; placements=" << snapshot.added.size() << '\n';
}
```

## 3. Build and run

The first build compiles the SDK and takes several minutes. The checkout has a
font to try:

```sh
cmake -S . -B build -G Ninja
cmake --build build
./build/font_host /path/to/x3d-cpp/third_party/fonts/LiberationSans-Regular.ttf
```

```text
glyph ready; placements=1
```

## Next steps

- To draw rasterized glyphs, also supply a
  [glyph atlas](../reference/subsystems/extract-text.md#optional-glyph-atlas).
- [Font metrics](../reference/subsystems/system-font-metrics.md) has the
  adapter contract, for a host with its own font library.
- [Supply resources through the seams](supply-resources.md) covers the other
  callbacks.
