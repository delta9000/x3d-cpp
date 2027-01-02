# Browser viewer and WebGPU renderer

The x3d-cpp C ABI compiled to WebAssembly, drawn with WebGPU, or WebGL2 where the browser has none.

```sh
rustup target add wasm32-unknown-unknown
source emsdk_env.sh && mise run web    # stages build-web/site/
```

Documentation: [Browser viewer](../../docs/wiki/reference/examples/web.md) and
[WebGPU renderer](../../docs/wiki/reference/examples/webgpu.md).
