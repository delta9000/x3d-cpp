### Changed

- Readers warn about content they drop or replace. `x3d validate` reports it,
  and `x3d convert` needs `--allow-lossy` for all but the enum values:
    - a USE of a name no earlier node has, in every encoding
    - a node replaced by a later one in the same SFNode field
    - an enum value the field does not list, such as `fogType="BOGUS"`
    - a number, string or list where ClassicVRML expects a node
    - a JSON value that is not an object where a node or statement belongs
    - an XML attribute given twice
- The default value of a Script, shader or prototype `field` is checked like a
  node field's value: `x3d validate` reports a short tuple or a bad number.
- An XML attribute value with an unescaped quote inside, and an IMPORT without
  an `inlineDEF` or `importedDEF`, are reader warnings. The first went to
  standard error, the second was silent.

### Fixed

- ClassicVRML and VRML97 keep the whole value of a prototype instance field the
  prototype does not declare. `size 1 2 3` was cut to `1`, and lists were lost.
- A NULL at the start of a node list inside an unknown node no longer turns the
  list into text.
- Backslashes in the string lists of unknown nodes and undeclared instance
  fields survive a conversion, and the number `.1` there becomes `0.1` in JSON,
  not `0.10000000000000001`.
- `DEF` where a ClassicVRML field name belongs no longer renames the enclosing
  node.
- The JSON reader accepts a single object in place of a one-element array for
  `component`, `unit`, `meta` and every `-children`. They were dropped.
