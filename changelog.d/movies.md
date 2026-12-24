### Added

- The [desktop browser](docs/wiki/reference/desktop-browser.md) and the
  [native wgpu host](docs/wiki/reference/examples/wgpu-host.md#movies) play
  MovieTextures: MPEG-1 movies with MP2 sound, decoded on threads of their own.
- The C ABI (minor 11) [opens and decodes movies](docs/wiki/reference/c-api/render-feed.md#movies).
  `x3d_session_movie_at` lists a scene's MovieTextures with the time each shows,
  `x3d_movie_open` and `x3d_movie_frame_at` decode on any thread, and
  `x3d_session_set_movie` gives a movie's size, duration and sound to the session.
  The `x3d` Rust crate has `Movie` and `Session::movies`.
- `SceneExtractor::movies()` lists the MovieTextures of a scene, and
  `io::plmpeg::Movie` opens one from memory.

### Changed

- `SoundSystem::setMovieTrack` replaces `setMovieAudioDecoder`: the host opens a movie
  once and gives its sound to the scene. The sound decodes while it plays and keeps its
  channels. `io::plmpeg::Movie::sound()` replaces `makePlMpegMovieAudioDecoder`.
- Seeking in an MPEG-1 movie starts at the nearest intra picture. It decoded from the
  start of the file.

### Fixed

- A movie's sound follows its picture through seeks, loops and reverse playback.
- Decoding an MPEG-1 movie no longer moves the rest of the file in memory for every picture.
