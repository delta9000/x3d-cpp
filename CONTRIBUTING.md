# Contributing to x3d-cpp

Bug reports, test scenes, documentation fixes and code are all welcome. A
small scene that x3d-cpp gets wrong is one of the most useful things you can
send: [open an issue](https://github.com/delta9000/x3d-cpp/issues/new/choose).

To change the code or the docs:

1. Set up a checkout: [prerequisites](docs/wiki/reference/build-and-tasks.md#prerequisites).
   The tasks run through [mise](https://mise.jdx.dev/); `mise tasks` lists them.
2. Branch off `main` and make the change, with a test that fails without it.
3. Update the docs in the same diff.
4. Get `mise run ci` green, then open a pull request.

Coding agents start from [`AGENTS.md`](AGENTS.md), which has the project's rules.

For anything large, open an issue first so the approach can be agreed before
you write it. To-dos are plain GitHub issues. Gaps against the X3D
specification go in
[`docs/conformance/findings/`](docs/wiki/how-to/audit-a-requirement.md#record-a-finding)
instead.

| Task | Guide |
|---|---|
| Build, run the gates and update the docs | [Verify a change](docs/wiki/how-to/verify-a-change.md) |
| Add a C API call | [Add a C API call](docs/wiki/how-to/add-a-c-api-call.md) |
| Report a bug or a security problem | [Report a bug with a scene](docs/wiki/how-to/report-a-bug.md) |
| Know what a release may break | [API stability](docs/wiki/reference/api-stability.md) |
| Change the generator output | [Regenerate the golden bindings](docs/wiki/how-to/regenerate-goldens.md) |
| Write or move documentation | [Documentation conventions](docs/wiki/reference/doc-conventions.md) |

The pull request checklist is
[`.github/PULL_REQUEST_TEMPLATE.md`](.github/PULL_REQUEST_TEMPLATE.md): a
conformance claim you can point at, a test that fails without your change (or
a stated N/A), and the docs updated in the same diff.
