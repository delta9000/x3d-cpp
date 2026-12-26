### Fixed

- `Browser.createX3DFromURL` delivered nothing when the host took longer than a Script's call budget to fetch
  the file. Only parsing counts towards the budget now.
- Vehicles on jointed wheels moved slightly differently on macOS than on Linux.
