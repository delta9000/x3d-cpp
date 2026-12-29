### Fixed

- A tick never ended when Scripts kept adding themselves back from `shutdown()` and leaving again. After four
  such rounds the rest now waits for the next tick.
- The OpenGL example renderer could light a scene with the wrong environment map, when the pixels of two maps
  came from the scene file.
