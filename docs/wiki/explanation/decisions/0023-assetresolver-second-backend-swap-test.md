---
title: "ADR-0023: Second AssetResolver/IO Backend (S3 SDK) + Behavioral Swap-Test as the Genericity Proof"
summary: libcurl and S3 backends proved the AssetResolver callback generic; the S3 backend was removed because nothing used it.
tags: [adr, seam, genericity, assetresolver, io, libcurl, s3, swap-test, ci-gate, thesis]
updated: 2026-12-23
related:
  - 0022-scriptengine-second-backend-swap-test.md
  - ../architecture.md
  - ../../reference/subsystems/system-asset-io.md
  - ../../reference/seam-matrix.md
  - 0019-physics-seam.md
---

# ADR-0023: Second AssetResolver/IO Backend (S3 SDK) + Behavioral Swap-Test as the Genericity Proof

## Status

Accepted (2026-06-23). The S3 backend was removed on 2026-11-05.

## Context

`AssetResolver` turns a URL from the scene into bytes. Its only implementation
read local files, so the callback could have assumed a file path without anyone
noticing. LoadSensor, network EXTERNPROTO and external Script sources all needed a
network implementation next.

## Decision

- `runtime/io/curl/HttpResolver` implements the callback with libcurl, behind
  `X3D_CPP_BUILD_CURL`. No curl header reaches a consumer.
- An AWS SDK backend for `s3://` URLs served as the independent second
  implementation required by [ADR-0022](0022-scriptengine-second-backend-swap-test.md).
  Both returned equal bytes, and equal failures for missing keys, with no change
  to the callback.
- The S3 backend was then removed with its SDK dependency and test service,
  because no consumer selected it.

## Consequences

- `AssetResolver`, `AssetResult` and `AssetKind` are a stable interface.
- Local files, HTTP and FTP have in-tree implementations. Any other store is a
  host callback.
- `x3d_assetresolver_swap` still checks the curl backend against an in-process
  HTTP server.

## Related

- [Architecture](../architecture.md)
- [Asset resolution](../../reference/subsystems/system-asset-io.md)
- [Seam matrix](../../reference/seam-matrix.md)
- [ADR-0019: Physics seam](0019-physics-seam.md)
- [Original design](https://github.com/delta9000/x3d-cpp/blob/db23737f43f9ec16d983583834c40c70c810bf63/docs/superpowers/specs/2026-06-23-assetresolver-http-design.md)
