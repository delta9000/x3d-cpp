### Fixed

- An XML string list without double quotes, such as `string='Hello World'` or `url='my world.x3d'`, reads as one
  string. It was split at every space, so the Text had two lines and the Inline had two addresses.
  `x3d validate` warns about the missing quotes.
