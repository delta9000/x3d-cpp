### Added

- A [download page](https://delta9000.github.io/x3d-cpp/download/) with the newest nightly packages of the
  desktop browser for Linux, macOS and Windows.
- Guides to [install and start](docs/wiki/how-to/use-the-desktop-browser.md) and to
  [build](docs/wiki/how-to/build-the-desktop-browser.md) the desktop browser on Linux, macOS and Windows,
  to [answer what a world asks](docs/wiki/how-to/allow-what-a-world-asks.md), and to
  [control a world from another program](docs/wiki/how-to/control-a-world-from-another-program.md).
- The desktop browser's menu has Help and About, with the version, commit and graphics driver to copy
  into a report. `x3d-browser --version` prints the version.

### Fixed

- A newer nightly `.deb` of the desktop browser replaces an installed one.
- The desktop browser says which graphics driver is missing when it cannot start, also when it starts from a menu.
- The first window of the desktop browser fits on a 1366 by 768 screen.
- `x3d-browser` ends with an error for an unknown option, and its build lists every missing tool at the start.
