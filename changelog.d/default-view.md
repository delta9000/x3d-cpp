### Fixed

- A world without a Background is black in every in-tree renderer and in the desktop browser, as the default
  `skyColor` asks. It was dark blue.
- The desktop browser starts a world without a Viewpoint at the default one, 10 m from the origin. It moved back
  until the whole world showed. glTF models and splat captures still open whole.
- The desktop browser's pictures from each viewpoint wait until every shape has its image. Shapes that share
  an image could still be white in them.
