### Fixed

- Closing a world never ended when a Script's `shutdown()` added Scripts that did the same. No Script starts
  while a world closes now.
- Chains of joints moved slightly differently on ARM processors than on others.
