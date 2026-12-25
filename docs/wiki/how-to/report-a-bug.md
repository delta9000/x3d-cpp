---
title: Report a bug with a scene
summary: What to attach and state so a parsing, ticking or extraction bug can be reproduced.
tags: [how-to, contributing, issue, security]
updated: 2026-12-25
related:
  - ../reference/subsystems/parse-readers.md
---

# Report a bug with a scene

## 1. Reduce the scene

Attach the smallest X3D scene that still shows the problem. Remove textures
and Inlines unless they are the bug.

## 2. State the facts

- The encoding: XML, ClassicVRML, VRML97 or JSON.
- The X3D version the file declares.
- The SDK revision (`git rev-parse --short HEAD` in the checkout, or
  `x3d --version` for a release), operating system, compiler, and enabled backends.
  For the desktop browser, what Menu, About, Copy gives.
- The command or minimal host code that reproduces the problem.
- What you expected the parser, the tick or the extraction to do, and what it
  did.

## 3. Check the declared X3D version

Run the validator on the reduced scene, with the installed `x3d` or
`build/x3d` from a checkout:

```sh
x3d validate scene.x3d
```

If the validator reports a `[version]` error, check the node or field and the
required version named in the diagnostic. The reader can retain that content
and report a version warning; see
[Parse readers](../reference/subsystems/parse-readers.md).

## 4. Decide whether it is a security issue

The SDK parses untrusted input. Treat these as security-relevant:

- a parser crash
- unbounded memory growth
- a hang
- unexpected file access

Contact the maintainer privately before publishing the scene or opening an
issue for a potential vulnerability.

## 5. File it

Open a [GitHub issue](https://github.com/delta9000/x3d-cpp/issues/new/choose) for an
ordinary bug and include the facts above. If you are contributing a confirmed
gap against the X3D specification,
[record a finding](audit-a-requirement.md#record-a-finding).
