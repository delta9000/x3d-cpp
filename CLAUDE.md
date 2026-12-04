# x3d-cpp — project instructions

Headless, renderer-agnostic X3D domain-runtime SDK. One-person project: correctness matters,
process doesn't. Task runner is **mise** (`mise tasks`); the in-repo wiki (`docs/wiki/`,
`mise run docs`) is the knowledge home.

Work is: branch off `main`, make the change, `mise run ci` green, docs updated in the same
diff, PR. To-dos are plain GitHub issues; conformance gaps go in
`docs/conformance/findings.yaml`. No specs, plans, or cards required — write an ADR
(`docs/wiki/explanation/decisions/NNNN-*.md`) only when you make a binding design decision.

## Docs are part of the diff

The docs have drifted from the code before (`physics.md` claimed "no events surfaced" after
contact reporting shipped; Followers shipped with no page). When you change `runtime/`,
`tools/`, or `include/x3d/`:

1. Find the pages that cite or describe what you changed (grep the wiki for the file and
   symbol names; a new file with no citations probably needs a page).
2. Update them in the same change:
   - `docs/wiki/reference/subsystems/<name>.md` (new subsystem → new page + `mkdocs.yml` nav)
   - `docs/conformance/findings.yaml`, then `mise run conformance` (never hand-edit the
     generated `.md`)
   - `docs/wiki/reference/capabilities.md`
   - root `NOTICE` if you added a third-party dependency or backend

The old dated specs and plans (`docs/superpowers/`, `docs/plans/`, `sai/docs/plans/`) were removed
from the tree; they live in git history at `db23737`. Don't recreate them: decisions go in ADRs,
behaviour in subsystem pages.

## Embedding and control

Hosts embed the runtime through the C++ SDK (`include/x3d/`) or the C ABI (`adapters/c_api`);
other processes control a running scene over X3DRC (`adapters/x3drc`). The old `sai/` SDK and
its native provider were retired (ADR-0098; source at `5da1870`). "SAI" now names only the
Script binding surface (`runtime/script/SaiContext`, the Java Script API in
`adapters/x3drc/java`) and spec citations. `docs/conformance/sai-services.yaml` is that Script
register.

## Documentation layout

All prose docs are one Diataxis tree under `docs/wiki/`: `tutorials/`, `how-to/`,
`reference/` (subsystem pages in `reference/subsystems/`, example pages in
`reference/examples/`) and `explanation/` (ADRs in `explanation/decisions/`). Rules are in
`docs/wiki/reference/doc-conventions.md`. One purpose per page; state a fact once in reference;
tables over paragraphs. `README.md`, `CONTRIBUTING.md` and the example READMEs are pointers
into the tree; don't grow them.

## Verify before claiming "shipped / covered"

Don't relay doc language about what's done — read the code and list what's actually wired
vs. ignored. For partial seams, name the ignored fields.

## Gates

`mise run ci` is what hard-fails (`mise tasks info ci` lists its parts). `mise run ci-all`
adds sanitizers and the example renderers; run it before pushing risky C++ changes.
`mise run docs-build` is the wiki's strict gate (dead links, nav orphans).

## Commits

No `Claude-Session:` trailers or `claude.ai/code/session_…` URLs in commits or PR bodies.
Keep them tool-agnostic.
