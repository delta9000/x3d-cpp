---
title: Seams, ports and backends
summary: Why resource IO and engines sit behind host-supplied interfaces, and what comparing two backends proves.
tags: [explanation, seams, embedding]
updated: 2026-12-25
related:
  - architecture.md
  - ../reference/seam-matrix.md
  - ../how-to/supply-resources.md
---

# Seams, ports and backends

The simulation and extraction core does no resource IO of its own. It doesn't
decode an image, rasterize a glyph, run a script engine or open a socket.
Each of those is a *seam*: an interface the core defines and the host fills in.

## The idea

A seam is a port in the ports-and-adapters sense, also called a service
provider interface. The core owns the interface. The host supplies the adapter,
which this project calls a *backend*. Most seams are a `std::function` value;
the script seam is an abstract class.

The split lets the SDK fit a host's existing file access, caching, image
formats, fonts and threading. Each interface gives the host control over one
of those choices while keeping its dependencies outside the core. The same
runtime can then serve a game engine, a CAVE or a command-line converter.

## How an interface is shown to be general

An interface designed around a single implementation tends to carry that
implementation's assumptions. A seam counts as general only when a second,
independent backend passes the same tests
([ADR-0022](decisions/0022-scriptengine-second-backend-swap-test.md)).

Once that was shown, second backends that nobody used were removed: S3 file
access, FreeType, miniaudio and Theora. The remaining pairs, such as stb_image and
Wuffs, are both useful and still compared in CI.

The [seam matrix](../reference/seam-matrix.md) lists every seam with its
implementations, tests and stability.

## What works without any setup

| Need | Default | Alternatives in the tree |
|---|---|---|
| Local files named by a scene | Read from the scene's own directory | Host resolvers, curl for HTTP and FTP |
| Images | None: textures fall back | stb_image, Wuffs, KTX2 |
| Fonts | Fixed-width metrics | stb_truetype; a host can also shape whole lines |
| Scripts | None until the host attaches an engine | QuickJS (built by default), Duktape |
| Sound | Built-in processing; the host plays the samples | WAV decoder, MP3 through libmpg123 |
| Movies | None | pl_mpeg for MPEG-1 |
| Physics | None | Jolt |
| Geospatial conversion | Built-in | PROJ |
| DIS network | None; loopback for scenes in one process | UDP |

Optional backends are chosen with the `X3D_CPP_BUILD_*` options
([Build and mise tasks](../reference/build-and-tasks.md)). Building one makes it
available. The host still connects it to the session, except in the C library, which
carries the script engine, physics, movie decoder and DIS network it was built with.

## Files the core opens itself

`parseFile` and the default Inline and EXTERNPROTO resolvers read local files, because
a scene that includes other files cannot load without them. They stay inside the
scene's directory. A host that must control every read passes its own resolvers; see
[Supply resources through the seams](../how-to/supply-resources.md).

## Related

- [Architecture](architecture.md)
