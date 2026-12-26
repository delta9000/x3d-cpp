### Fixed

- A Script that adds ROUTEs to many nodes it has created no longer slows down with each node. The runtime searched all
  of them on every `addRoute` call.
