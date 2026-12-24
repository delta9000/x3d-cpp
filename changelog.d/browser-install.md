### Added

- Guides to [install and start](docs/wiki/how-to/use-the-desktop-browser.md) and to
  [build](docs/wiki/how-to/build-the-desktop-browser.md) the desktop browser on Linux, macOS and Windows.
- The desktop browser's menu has Help and About, with the version, commit and graphics driver to copy
  into a report. `x3d-browser --version` prints the version.

### Fixed

- A newer nightly `.deb` of the desktop browser replaces an installed one.
- `x3d-browser` ends with an error for an unknown option, and its build lists every missing tool at the start.
