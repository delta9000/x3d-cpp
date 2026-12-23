### Fixed

- `makeStbttFontMetrics`: sessions on different threads can share one FontMetrics. Two first uses at the same time
  used to race on its cache of font files. The [native host contract](docs/wiki/reference/native-host-contract.md)
  lists which SDK callbacks may be shared.
