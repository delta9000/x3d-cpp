### Changed

- Loading a scene takes about a third less time when it has many small nodes,
  and about a quarter less when it is mostly vertex data. The version, range and
  PROTO passes after parsing skip work that cannot apply, in every encoding.
