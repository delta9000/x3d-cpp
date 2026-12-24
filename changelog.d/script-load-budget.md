### Fixed

- A Script's time budget no longer covers the engine's own setup. On a slow or busy
  machine, or with a short `script_call_budget_ms`, a harmless Script failed to load
  and never ran.
