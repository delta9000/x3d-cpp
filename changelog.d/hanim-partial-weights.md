### Changed

- An H-Anim skin vertex whose `skinCoordWeight` values add to less than 1 keeps
  the rest of its weight at the bind position, so a lone weight of 0.5 moves it
  half way. The weights were divided by their sum. Sums above 1 still are. GPU
  skinning data (`SceneExtractor::skinStream`, `x3d_session_item_skin`) carries
  the rest as an influence of an identity matrix at the end of the palette, which
  `joint_count` includes.
- glTF export keeps such a vertex partly on the skin's frame joint, and import
  turns that back into weights that add to less than 1. Weights from other glTF,
  FBX and USD files are scaled to add to 1.
