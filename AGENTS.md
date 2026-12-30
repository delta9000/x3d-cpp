# x3d-cpp — project instructions

Headless, renderer-agnostic X3D 4.1 domain-runtime SDK. Own the scene semantics; leave pixels,
threads, clock, and I/O to the host. Solo-maintained: strict gates and truthful docs, zero spec
decks, plan files, or ticket ceremony. Task runner is **mise** (`mise tasks`); the wiki
(`docs/wiki/`, `mise run docs`) is the knowledge home.

Work is: branch off `main`, make the change, `mise run ci` green, docs updated in the same diff,
PR. Track to-dos in plain GitHub issues and conformance gaps in the findings register: a new
finding goes in its own file, `docs/conformance/findings/<topic>.yaml`, and an existing one is
updated where it stands, there or in `docs/conformance/findings.yaml`.
Write an ADR (`docs/wiki/explanation/decisions/NNNN-*.md`) only for a binding design decision.

## Build and test loop

A cold build of everything takes over 20 minutes on 4 cores; the one test binary that covers your
change takes a few. Before the first build, read
[Verify a change](docs/wiki/how-to/verify-a-change.md): which target covers which directory, how
to run one test case, and which headers rebuild half the tree. Give a build or a full `ctest` a
timeout of at least 30 minutes, or run it in the background.

Without mise, [Gate system](docs/wiki/reference/gates.md#commands-without-mise) has the command of
each gate.

| Task | Guide |
|---|---|
| Find the code of a subsystem | [Source map](docs/wiki/reference/source-map.md) |
| Add or extend a C API call | [Add a C API call](docs/wiki/how-to/add-a-c-api-call.md) |
| Add an `x3d` command | [Add a CLI command](docs/wiki/how-to/add-a-cli-command.md) |
| Add an end-to-end scene test | [Add a scene to the suite](docs/wiki/how-to/add-a-scene-to-the-suite.md) |
| Check behavior against a clause of the standard | [Add a spec model](docs/wiki/how-to/add-a-spec-model.md) |

## Core invariants

- **Host boundary:** Core `runtime/` stays renderer-free, thread-free, and free of wall-clock or
  hidden disk/network I/O. Advance time only from the host's tick, route bytes and assets through
  host resolvers (`AssetResolver`, `TextureResolver`, `InlineResolver`), and keep `runtime/ext/`
  behind its firewall (ADR-0001).
- **Hostile inputs:** Treat every scene, asset, shader, script, and X3DRC payload as untrusted.
  Bound counts, recursion depths (`runtime/RecursionLimits.hpp`), allocations, paths
  (`runtime/parse/PathConfine.hpp`), and budgets (`ParseLimits`, `runtime/ResourceBudget.hpp`)
  before reserving memory; propagate `std::bad_alloc`.
- **Generated bindings:** `generated_cpp_bindings/` and `runtime/validate/*.gen.inc` come from the
  X3D UOM via `src/x3d_cpp_gen/`. Edit the generator, run `mise run gen`, and verify with
  `mise run golden` instead of hand-editing generated files.
- **Seams and surface area:** Introduce a new abstraction seam only when a second concrete backend
  proves it (`docs/wiki/reference/seam-matrix.md`), and delete dead layers rather than carrying
  them (ADR-0098). Put non-template runtime implementations in `.cpp` files, keep headers free of
  `using namespace`, and keep internal/vendor headers out of `include/x3d/` and install rules.
  Profile before optimizing compile times or binary size (ADR-0006, ADR-0093).
- **Embedding, control, and interop:** Hosts embed through the C++ SDK (`include/x3d/`) or the C
  ABI (`adapters/c_api` — keep `x3d_c.map` and `X3D_C_API_VERSION`/`SOVERSION` in sync); other
  processes control a running scene over X3DRC (`adapters/x3drc`). The C++ runtime is canonical
  and the C ABI is the boundary for out-of-tree hosts (ADR-0122): a host-facing feature is done
  when the C ABI reaches it or `docs/wiki/reference/c-api/index.md` lists it as C++ only, and the
  adapter only marshals—scene rules go in `runtime/`. X3D is the behavioral spine—
  compose cleanly with glTF, USD, BVH, C99, X3DRC, and Wasm. The old `sai/` SDK was retired
  (ADR-0098; source at `5da1870`): "SAI" names only the Script binding surface
  (`runtime/script/SaiContext`, `adapters/x3drc/java`, register `docs/conformance/sai-services.yaml`)
  and spec citations.

## Verify before claiming "shipped / covered"

Read the code before describing what works: name what is wired and what is ignored. For partial
seams or components, explicitly list the ignored fields and record gaps in the findings register.

## Docs are part of the diff

When changing `runtime/`, `tools/`, `adapters/`, or `include/x3d/`:

1. Grep `docs/wiki/` for the changed file and symbol names; add a subsystem page if a new
   subsystem has none.
2. Update every affected reference in the same diff:
   - `docs/wiki/reference/subsystems/<name>.md` (new page → add to `mkdocs.yml` nav)
   - the findings register, then run `mise run conformance-gate` (the node reference, status page,
     errata page and `model.json` are rendered by the wiki build and not committed)
   - `docs/wiki/reference/capabilities.md`
   - `changelog.d/<topic>.md` for a notable change (not `CHANGELOG.md`, where parallel branches
     conflict)
   - root `NOTICE` when adding a third-party dependency or backend

All prose docs live in one Diataxis tree under `docs/wiki/` (`tutorials/`, `how-to/`,
`reference/subsystems/`, `reference/examples/`, `explanation/decisions/`). Follow
`docs/wiki/reference/doc-conventions.md` (one purpose per page, state a fact once in reference,
tables over paragraphs). Keep `README.md`, `CONTRIBUTING.md`, and example READMEs as thin pointers
into the wiki. Dated spec/plan folders were retired at `db23737`: record decisions in ADRs and
behavior in subsystem pages.

## Gates and commits

- `mise run ci` is the hard gate (`mise tasks info ci` lists its parts).
- `mise run ci-all` adds sanitizers, Jolt physics, import backends, example renderers, and Java
  Script host tests; run it before pushing risky C++ changes.
- `mise run docs-build` is the strict wiki gate (dead links, nav orphans).
- Keep commits and PR bodies tool-agnostic (no `Claude-Session:` trailers or `claude.ai/code/…`
  URLs).
