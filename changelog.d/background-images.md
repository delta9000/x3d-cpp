### Changed

- The desktop browser decodes images in the background. A world with 300 images of 1024 x 1024 pixels shows its
  first picture after 1.9 s instead of 5.8 s on a software GPU, and moves while the rest come in.
- An image that arrives from the web no longer rebuilds the whole world in the desktop browser. Only the shapes
  that wait for one are read again.
