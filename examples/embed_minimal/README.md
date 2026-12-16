# Minimal x3d-cpp embedder

A small C++ host. It adds the x3d-cpp source tree to its own build with
`add_subdirectory` and links `x3d_cpp::sdk`; x3d-cpp installs no C++ package
([ADR-0127](../../docs/wiki/explanation/decisions/0127-install-ships-the-c-abi.md)).

```sh
cmake -S . -B build -G Ninja          # -DX3D_CPP_SOURCE_DIR=/path/to/x3d-cpp elsewhere
cmake --build build
./build/x3d_embed_authoring          # writes hello.x3d
./build/x3d_embed_minimal            # parses it back and extracts the mesh
```

The x3d-cpp build checks the same programs as `x3d_authoring_link_contract`,
`x3d_embed_consumer`, `x3d_native_host_contract`, `x3d_embed_script` and
`x3d_ext_embed_example`. What each program shows is in
[docs/wiki/reference/examples/index.md](../../docs/wiki/reference/examples/index.md).
The rules `native_host.cpp` checks are in
[docs/wiki/reference/native-host-contract.md](../../docs/wiki/reference/native-host-contract.md).
