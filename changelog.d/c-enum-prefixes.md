### Changed

- C API: the enumeration types are C enumerations and not `uint32_t`, so C++ rejects a constant of
  another one in an assignment or argument, and GCC and Clang can warn about it in C. Sizes and
  values are the same. C++ hosts cast where they pass a plain integer. In Swift the constants have
  their enumeration's type, and in Rust `sys::x3d_status` is unsigned.
- C API: each enumeration's constants have a prefix no other enumeration shares. The values are
  the same, so built hosts keep working; source that names an old constant no longer compiles. The
  Python `x3d_c.abi`, Rust `sys` and browser `C` constants have the new names too.

  | Type | Old prefix | New prefix |
  |---|---|---|
  | `x3d_resource_kind` | `X3D_RESOURCE_` | `X3D_RESOURCE_KIND_` |
  | `x3d_resource_status` | `X3D_RESOURCE_` | `X3D_RESOURCE_STATUS_` |
  | `x3d_diagnostic_category` | `X3D_DIAGNOSTIC_` | `X3D_DIAGNOSTIC_CATEGORY_` |
  | `x3d_diagnostic_severity` | `X3D_DIAGNOSTIC_` | `X3D_DIAGNOSTIC_SEVERITY_` |
  | `x3d_topology` | `X3D_` | `X3D_TOPOLOGY_` |
  | `x3d_texture_slot` | `X3D_TEXTURE_` | `X3D_TEXTURE_SLOT_` |
  | `x3d_texture_source` | `X3D_TEXTURE_` | `X3D_TEXTURE_SOURCE_` |
  | `x3d_item_kind` | `X3D_ITEM_` | `X3D_ITEM_KIND_` |
  | `x3d_item_role` | `X3D_ITEM_` | `X3D_ITEM_ROLE_` |
  | `x3d_volume_kind` | `X3D_VOLUME_` | `X3D_VOLUME_KIND_` |
  | `x3d_shader_stage` | `X3D_SHADER_` | `X3D_SHADER_STAGE_` |
  | `x3d_shader_scalar` | `X3D_SHADER_` | `X3D_SHADER_SCALAR_` |
  | Results of `x3d_shader_validator` and `x3d_shader_stage_compiler` | `X3D_SHADER_` | `X3D_SHADER_CHECK_` |
  | `x3d_nav_mode` | `X3D_NAV_` | `X3D_NAV_MODE_` |
