---
title: Add a CLI command
summary: Extend CLI dispatch, argument handling, and observable tests.
tags: [how-to, cli]
updated: 2026-12-23
related:
  - ../reference/subsystems/cli-suite.md
  - ../reference/gates.md
---

# Add a CLI command

Each [CLI command](../reference/subsystems/cli-suite.md) has a handler in
`tools/x3d_cli/`. See `cmdExtract` in `tools/x3d_cli/extract.cpp` for file
processing and `cmdSim` in `tools/x3d_cli/sim.cpp` for runtime setup.

## Add the handler

Declare `int cmdName(const std::vector<std::string> &args)` in the
`x3d::cli` namespace in `tools/x3d_cli/detail.hpp`. Define it in
`tools/x3d_cli/<name>.cpp` in the same namespace and include `"detail.hpp"`.
Add the source file to the `x3d_cli` target in `cmake/x3d/cli.cmake`.
`main` passes the arguments after the subcommand name.

Handle help before opening input. Reject missing option values, unknown flags,
and surplus positional arguments. Use the existing conventions:

| Exit code | Meaning |
|---|---|
| `0` | Success, including help and successfully processed empty results |
| `1` | Usage error |
| `2` | Parse, IO, or serialization failure |
| `3` | Reported validation issues |

Use `detail::parseInput(path)` for scene input and `detail::surfaceWarnings(doc)`
for reader, range, and PROTO notices. Report failures on stderr. For string
output, use `detail::writeOutput(destination, content)`. An empty destination
writes to stdout. These helpers are defined in `tools/x3d_cli/detail.cpp`.

## Register dispatch and help

Update the dispatch table and top-level help in `tools/x3d_cli.cpp`.
Add `{name, brief, x3d::cli::cmdName}` to `kCmds` and a corresponding line
to `kTopUsage`. Verify that top-level and command help agree with the
accepted options.

## Add observable checks

Extend `tools/tests/x3d_cli_test.sh`. Its CMake registration supplies the CLI,
fixture directory, golden directory, physics availability flag, and repository
root. Add fixtures under `tools/x3d-cli/fixtures/` when needed.

Check help, no arguments, unknown options, missing files, and successful output.
Assert the expected output as well as the exit code. For runtime behavior, use
a fixture with a known change. See `tools/x3d-cli/sim_behavior_test.cpp`.

From the checkout, build the `x3d_cli` target and run its test. CMake names
the resulting executable `build/x3d`.

```sh
cmake --preset dev
cmake --build --preset dev --target x3d_cli -j3
ctest --preset dev -R x3d_cli_test --output-on-failure
```

If the command changes an existing corpus contract, inspect the
[regression gate](../reference/gates.md#corpus-regressions) before refreshing baselines.
Run `mise tasks` for the maintained build and verification commands.
