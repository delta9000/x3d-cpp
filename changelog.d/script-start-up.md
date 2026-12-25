### Changed

- Scripts start faster and use less memory. With the default QuickJS engine, a scene with 500 small Scripts loads them
  in about 0.4 s, down from 1.9 s, and they hold 40% less memory.
  The optional Duktape engine loads Scripts about four times faster.
- `toString()` of a built-in Script function such as `SFVec3f` gives `[native code]` in place of its source on QuickJS.
