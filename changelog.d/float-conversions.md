### Fixed

- SFImage pixels that a Script builds with bitwise operators keep their bits when
  the first byte is 0x80 or more. The Duktape backend made them 0, and QuickJS
  left the result to the processor.
- A DICOM volume whose rescale slope takes some values to infinity keeps its
  other grey levels. They all became black before.
