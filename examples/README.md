# x3d-cpp examples

| Directory or file | What it is |
|---|---|
| `01_*.cpp`, `02_*.cpp`, `03_*.cpp` | Headless programs on the public `x3d::sdk` façade; built and run as CTests |
| [`integrations/`](integrations/) | [160 independent C++ hosts](../docs/wiki/reference/examples/index.md#domain-integrations) with built-in data and result checks, including [domain explorations](../docs/wiki/reference/examples/explorations.md), [extreme cases](../docs/wiki/reference/examples/extremes.md) and a [report on 50 further SDK integrations](../docs/wiki/reference/examples/frontiers.md) |
| `embed_minimal/` | A C++ host project that adds the x3d-cpp source tree with `add_subdirectory` |
| `java_script/` | A Script node written in Java, with its scene |
| `cpu_raster/`, `poc_renderer/`, `x3d2svg/` | Renderers built on the extraction feed; off by default |
| `wgpu_host/` | A Rust host on the C ABI that draws with wgpu on Vulkan; `mise run wgpu-pixels` |
| `web/` | The C ABI in WebAssembly with a WebGPU viewer and renderer; `mise run web` |

What each one shows, its build option and its page are in
[docs/wiki/reference/examples/index.md](../docs/wiki/reference/examples/index.md).
