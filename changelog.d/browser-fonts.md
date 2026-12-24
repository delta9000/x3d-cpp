### Added

- The desktop browser draws Text in the system's fonts, with the letters of every script
  placed as they should be and smooth edges. It loads the fonts of a FontLibrary, web
  fonts included.
- `x3d_session_options.text_handler` (C ABI minor 11) lets a host shape whole lines of
  Text, as `FontShaper` does in C++.
- `x3d_session_font_library_count` and `x3d_session_font_library_at` (C ABI minor 11)
  list the fonts a scene brings along, as `SceneExtractor::fontLibraries` does in C++.

### Changed

- The WebGPU and wgpu renderers take the smaller of red and alpha as a glyph's coverage,
  so an atlas can have one channel.
