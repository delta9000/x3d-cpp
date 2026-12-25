### Fixed

- A Script that reaches its memory limit while QuickJS compiles code gets an "out of memory" error. The compiler could
  carry on with incomplete data, which could corrupt memory or crash the program.
