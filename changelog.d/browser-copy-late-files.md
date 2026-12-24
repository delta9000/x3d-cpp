### Changed

- A [copy of a world](docs/wiki/reference/desktop-browser.md#saving-a-copy) that the desktop
  browser saves has the files the world has not loaded yet, such as an Inline with
  `load="false"`. The dialog and Messages name the files that could not be read.

### Added

- `x3d_doc_resource_urls` (C ABI minor 20) lists the urls a document loads something from,
  now or later. In C++ it is `WriterOptions::seeResourceUrls`, in the `x3d` crate
  `Document::resource_urls`.
