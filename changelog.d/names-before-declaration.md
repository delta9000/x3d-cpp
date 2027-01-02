### Fixed

- A file that declares X3D 4.1 may put a USE before its DEF and an IMPORT before
  its Inline, in XML, ClassicVRML and JSON. Both used to be dropped.
- XML: a `<ProtoInstance USE>` inside an element of an unknown type is kept.
