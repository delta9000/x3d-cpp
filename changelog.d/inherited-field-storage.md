### Fixed

- Generated C++ accessors and reflection now see the same inherited field.
  For example, a visibility edit through `X3DBoundedObject` and metadata
  attached through `X3DNode` now survive export. Rebuild C++ consumers
  with the updated node library because the layout of affected nodes changed.
