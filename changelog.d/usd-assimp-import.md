### Added

- USD import reads Cube, Sphere, Cylinder, Cone, Capsule and Plane prims,
  points and curves, visibility (static and animated), instanceable prims and
  UsdUVTexture scale and bias, and leaves out guide and proxy geometry.
- Mesh import packs separate roughness, metallic and opacity images (USD,
  FBX, OBJ `map_d`, ...) into the one image an X3D material reads each from.
- Assimp import reads point clouds (OBJ, PLY) and files with only cameras,
  lights or animation, and finds textures named with a path of another
  machine.

### Fixed

- USD composition follows USD's strength order: layers no longer lose
  variants inside variants, inherited classes, layer offsets or relationship
  targets edited by several layers. Large instanced scenes load.
- USD polygons with more than four corners were left out.
- `.usdc` files lost `metersPerUnit`, time ranges and other doubles in optimized
  builds, and an animated transform with a default value stood still.
- A USD texture without coordinates colours the surface with one texel, as USD
  does, instead of being dropped.
- One unreadable mesh, material or missing reference no longer fails a USD file,
  and more USDA syntax and value types load.
- An imported node matrix with shear is kept exactly.
