---
title: "ADR-0092: DIS through a PDU-struct network seam"
summary: DIS nodes exchange plain PDU structs with a host network interface; an optional UDP backend encodes them.
tags: [adr, dis, network]
updated: 2026-12-25
related:
  - ../../reference/subsystems/dis.md
  - ../../reference/subsystems/event-cascade.md
---

# ADR-0092: DIS through a PDU-struct network seam

## Status

Accepted

## Context

§28 nodes read and write IEEE 1278.1 PDUs over UDP unicast, broadcast or
multicast, sometimes behind an RTP header or a multicast relay. The SDK is
headless and dependency-free by default, and hosts differ in how they reach a
DIS exercise: a UDP socket, an HLA or DIS gateway, a recorded log, or another
scene in the same process. Hand-writing a 1278.1 codec or a socket layer
duplicates maintained libraries.

## Decision

- `runtime/dis/DisPdu.hpp` defines the PDUs the nodes use as plain structs in
  DIS axes, and a `Network` that opens one `Channel` per endpoint. `DisSystem`
  depends only on that seam. A C host lets the nodes use UDP through `dis_handler`
  ([DIS](../../reference/c-api/services.md#dis)).
- `LoopbackNetwork` ships in the core for tests and for scenes sharing one
  process.
- The optional `X3D_CPP_BUILD_DIS` backend encodes IEEE 1278.1 version 6 PDUs
  with open-dis-cpp (BSD-2-Clause) and moves datagrams with standalone asio
  (BSL-1.0). Both stay private to `UdpDisNetwork.cpp`. It decodes PDUs itself
  by type, after checking the datagram is as long as its counts declare,
  instead of `PduFactory`, which reads a fixed 1500 bytes. It reads and writes
  the Transmitter PDU's modulation parameters and antenna pattern as octets
  itself, because open-dis models them as 12-byte records.
- open-dis-cpp's sources are compiled into a private static library, because
  its CMake project installs itself unconditionally. Both libraries are pinned
  by commit.
- An EspduTransform with `geoCoords` speaks geocentric coordinates, as real
  exercises do; without them it uses the §28.3.3 axis change literally.
- Dead reckoning (IEEE 1278.1 algorithms 1–9) lives in the core, because
  readers extrapolate every tick whatever the transport.
- Where clause 28 leaves a rule open, `DisSystem` takes the interpretations in
  the [DIS subsystem page](../../reference/subsystems/dis.md#interpretations).

## Consequences

- Scenes run DIS with no extra dependency over `LoopbackNetwork`, and hosts
  with another transport implement two virtual calls.
- The PDU structs carry the fields the X3D nodes have, plus the entity
  appearance word, whose deactivated bit retires entities. Fields neither
  uses, such as capabilities, are sent as zero and dropped on receive.
- Network input is bounded: buffered PDUs, datagrams per receive, managed
  entities and the entities created in one tick are capped, and non-finite numbers are zeroed.
- PDUs are version 6 on the wire, the version the X3D DIS nodes describe.

## Related

- [Event cascade](../../reference/subsystems/event-cascade.md)
