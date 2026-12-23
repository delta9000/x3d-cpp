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

Walk the arguments with `Args` from `tools/cli_args.hpp`:

```cpp
if (args.empty()) {
    std::cerr << kUsage;
    return 1;
}
Args a(args);
if (a.wantsHelp()) {
    std::cout << kUsage;
    return 0;
}
std::string inPath, outPath, v;
int count = 1;
bool quiet = false;
while (a.next()) {
    if (a.output("-o", outPath)) continue;
    if (a.value("--count", v)) count = parseInteger("--count", v, 1, 100);
    else if (a.flag("--quiet")) quiet = true;
    else a.input(inPath);  // the one input path; rejects unknown options
}
if (inPath.empty()) throw UsageError("missing input file");
```

`Args` reports missing values, unknown options and surplus arguments by
throwing `UsageError`; throw it for the command's own checks too, before
opening any file. `main` prints the message with a pointer to the command's help
and exits 1. Any other exception is printed as `error: <what>` and exits 2.
[Exit codes](../reference/subsystems/cli-suite.md#commands) are shared by all
commands.

Use `detail::loadInput(path)` for scene input and `printWarnings(doc, std::cerr)`
from `tools/cli_report.hpp` for its reader, range, PROTO and Inline warnings;
print other scene text through `printable()`. For string output, use
`detail::writeOutput(destination, content)`; an empty destination is stdout.

## Register dispatch and help

Add `{name, brief, x3d::cli::cmdName}` to `kCmds` in `tools/x3d_cli.cpp`; the
top-level help lists that table. Verify that the command's help agrees with the
options it accepts, and add them to the
[options table](../reference/subsystems/cli-suite.md#options).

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
