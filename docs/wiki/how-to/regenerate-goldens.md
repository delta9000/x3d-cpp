---
title: Regenerate the golden bindings
summary: Regenerate committed bindings after an intentional generator change.
tags: [how-to, golden]
updated: 2026-12-23
related:
  - ../reference/gates.md
  - ../explanation/decisions/0005-golden-files-in-git.md
---

# Regenerate the golden bindings

Regenerate the committed output after editing the generator's templates,
emitters, or input model. [Gate system](../reference/gates.md#generated-bindings) ·
[Golden files in Git](../explanation/decisions/0005-golden-files-in-git.md)

## Regenerate and review

From the checkout, install the pinned tools and regenerate:

```sh
mise install
mise run gen
git status --short
git diff -- generated_cpp_bindings/ '*.gen.inc'
```

`gen` writes the bindings, the profile tables in `runtime/validate/` and the
field-default table in `runtime/codecs/tests/`. Review the changed files and any
new generated sources that `git status` lists. Include the intended
generated output with the generator change. Check that the golden comparison
passes:

```sh
mise run golden
```

## Diagnose drift

If the comparison reports drift, check the input model and generator diff.
Verify that your formatter matches the pin in `mise.toml`:

```sh
mise exec -- clang-format --version
```

If you set `CLANG_FORMAT`, check that executable's version. Correct a version
mismatch before regenerating.

For CLI and canonical corpus baselines, see the
[corpus regression gate](../reference/gates.md#corpus-regressions).
