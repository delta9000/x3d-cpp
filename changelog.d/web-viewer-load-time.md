### Changed

- The browser viewer pages fetch the wasm runtime, the page modules and the
  world side by side instead of one after another. On a connection with 165 ms
  latency the first frame comes 1.3 s sooner (4.7 s to 3.4 s).
