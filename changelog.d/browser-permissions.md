### Added

- A world in the [desktop browser](docs/wiki/reference/desktop-browser.md#permissions) can
  read files outside its folder, hear the microphone, exchange DIS messages and start an
  email, once the user agrees. An answer can hold for good, and the settings take it back.
- C ABI minor 17: `x3d_session_options.audio_input_handler` gives a MicrophoneSource or
  StreamAudioSource its [sound](docs/wiki/reference/c-api/services.md#audio), and
  `dis_handler` lets [DIS nodes](docs/wiki/reference/c-api/services.md#dis) use UDP.

### Fixed

- The desktop browser opens a glTF model from the web that keeps its buffers in files of
  their own.
