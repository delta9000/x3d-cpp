### Fixed

- glTF glass (`KHR_materials_transmission`) stays visible: it keeps its surface
  reflection and takes the tint of its base colour and `KHR_materials_volume`.
- glTF import reads `KHR_node_visibility`, static and animated, and no longer
  refuses a file because it requires a `KHR_materials_*` extension.
- glTF unlit, line and point colours are converted between glTF's linear and
  X3D's display colour space on import and export. They came out too dark.
- glTF primitives without a material get glTF's default material, and triangles
  without normals are flat shaded.
- A local url with percent escapes, such as `my%20box.glb`, opens `my box.glb`.
