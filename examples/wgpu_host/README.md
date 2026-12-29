# Native wgpu host (`x3d-wgpu`)

A Rust program that draws X3D scenes on Vulkan through the x3d-cpp C ABI, with
the shaders of the browser renderer.

```sh
mise run wgpu-pixels    # builds it, then compares it with the CPU rasterizer
```

Documentation: [docs/wiki/reference/examples/wgpu-host.md](../../docs/wiki/reference/examples/wgpu-host.md)
(prerequisites, a build without the comparison and command-line flags).
[Embed the wgpu renderer](../../docs/wiki/reference/examples/wgpu-host-embedding.md)
covers its use as a library. All examples are listed in
[docs/wiki/reference/examples/index.md](../../docs/wiki/reference/examples/index.md).
