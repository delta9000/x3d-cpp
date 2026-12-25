### Fixed

- Writing the same `url` to an Inline again after its load failed now loads it
  again. Before, only a different value or a cycle of `load` did.
- A long session no longer keeps a record of each node that an unloaded Inline
  had brought in, and a new node at the address of such a node gets its events.
- An X3DRC session no longer keeps a record of each node and ROUTE that its
  clients inserted and removed again until 50,000 had gathered.
