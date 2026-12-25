### Changed

- The X3D playground lists files that did not load and shaders it could not use, marks the line
  of every message in the margin, and opens Anchors in a new tab. A missing texture or Inline
  used to leave the scene marked Valid, and Anchors did nothing. The source shows while the
  runtime downloads.

### Fixed

- Messages from the WebAssembly build name the right line. Every line of an XML or JSON scene
  came out as 4294967295.
- `x3d view` lists an EXTERNPROTO file that did not load, with the reason.
