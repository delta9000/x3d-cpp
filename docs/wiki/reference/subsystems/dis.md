---
title: Distributed Interactive Simulation
summary: How the X3D §28 DIS nodes read and write IEEE 1278.1 PDUs through a host network seam, dead-reckon remote entities and manage entities by type.
tags: [subsystem, events, dis, network]
updated: 2026-12-03
related:
  - event-cascade.md
  - dirty-bounds-transform.md
  - geospatial.md
  - ../../explanation/decisions/0092-dis-network-seam.md
---

# Distributed Interactive Simulation

## Purpose

X3D §28 connects a scene to a DIS exercise. `EspduTransform` moves its children
with a networked entity, or publishes its own state; `TransmitterPdu`,
`ReceiverPdu` and `SignalPdu` mirror radio PDUs; `DISEntityManager` adds and
removes an `EspduTransform` for each entity it hears, with the model of the
best matching `DISEntityTypeMapping`. `DisSystem` runs all of this each tick.
The SDK has no socket or DIS-codec dependency: PDUs are plain structs, and a
host supplies a `dis::Network` that moves them. The optional UDP backend
implements that network with open-dis-cpp and asio.

## Key files

| File | Role |
|---|---|
| `runtime/dis/DisPdu.hpp` | PDU structs, `Pdu`, `Endpoint`, the `Channel` and `Network` seam, `LoopbackNetwork` |
| `runtime/dis/DisMath.hpp` | §28.3.3 axis change, DIS Euler angles, IEEE 1278.1 dead reckoning (`deadReckon`) |
| `runtime/events/DisSystem.hpp` | `DisSystem` and `installDis` |
| `runtime/events/X3DSceneBridge.cpp` | `attachDis`, called by `attachStandardRuntime` |
| `runtime/events/RuntimeSession.hpp` | `SessionOptions::disNetwork` |
| `runtime/scene/TransformSystem.hpp` | `EspduTransform` as a transform, with the geocentric frame of `geoCoords` |
| `runtime/io/dis/UdpDisNetwork.hpp` | Optional backend: `makeUdpDisNetwork`, `encodePdu`, `decodePdu` |

## Network seam

```cpp
namespace x3d::runtime::dis {
class Channel {            // one open endpoint
  virtual void send(const Pdu &pdu) = 0;
  virtual std::vector<Received> receive() = 0;   // every PDU since the last call
};
class Network {
  virtual std::shared_ptr<Channel> open(const Endpoint &endpoint) = 0;  // null if it cannot open
};
}
```

| Item | Rule |
|---|---|
| Endpoint | `address`, `port`, `multicastRelayHost`, `multicastRelayPort`, `rtpHeaderExpected` from the node's §28.2.3 fields. Nodes with equal endpoints share one channel. |
| Threading | `send` and `receive` are called from the thread that ticks the scene. |
| Coordinates | PDU locations, velocities and accelerations are in DIS axes: X3D (x, y, z) is DIS (x, −z, y). Orientation is DIS Euler psi, theta, phi. |
| Timestamp | Written PDUs carry the DIS relative timestamp of the scene time (units of 3600/2³¹ s past the hour, low bit 0). |
| No network | Every node behaves as standAlone: it reports its mode flags and sends nothing. |
| `LoopbackNetwork` | In-process: every channel on an address and port receives what any channel there sends, its own sends included. `inject` delivers a PDU as from a remote host; `sent` lists what was sent. |

Hosts pass the network as `SessionOptions::disNetwork`, or call
`DisSystem::setNetwork`, which reopens every endpoint on the next tick.

## Node behaviour

| Node / mode | Behaviour |
|---|---|
| All PDU nodes | `networkMode` sets `isStandAlone`, `isNetworkReader`, `isNetworkWriter`. |
| Reader | Accepts PDUs for its `siteID`/`applicationID`/`entityID` (plus `radioID` for radios). Applies them every `readInterval` (0 disables reading), posts every PDU field, `timestamp`, `isActive` and `isRtpHeaderHeard`. Inactive after 5 s with no PDU. |
| `EspduTransform` reader | Entity State fields set translation, rotation, velocities, type, marking and articulation (with `articulationParameterValueN_changed`). Between PDUs the transform is dead-reckoned with the PDU's algorithm. Fire PDUs from the entity set `fired1`, `firedTime`, munition fields and `firingRange`; Detonation PDUs set `isDetonated`, `detonateTime`, `detonationResult` and locations; Collision PDUs set `isCollided` and `collideTime`. |
| `EspduTransform` writer | Sends CreateEntity, then Entity State every `writeInterval` (0 disables), with angular velocity from the rotation change since the last write. Sends Fire when `fired1` or `fired2` becomes TRUE, Detonation when `detonationResult` or `detonationLocation` is written, Collision when `collisionType` is written; each event increments `eventNumber`. Sends RemoveEntity when it stops writing or leaves the scene. `set_articulationParameterValue0`–`7` store the value and increment its change indicator. |
| Radio nodes | `TransmitterPdu`, `ReceiverPdu` and `SignalPdu` read or write their PDU with every field the node has. |
| `DISEntityManager` | Hears Entity State PDUs for its `siteID`/`applicationID` (0 matches any), creates a reader `EspduTransform` for each new entity with an `Inline` of the most specific matching `DISEntityTypeMapping` url (0 fields are wildcards), posts it on `addedEntities`, and posts `removedEntities` on RemoveEntity or timeout. |
| Transform | `EspduTransform` composes like `Transform`. Non-zero `geoCoords` place it in the geocentric tangent frame at that point. |

### Dead reckoning

`deadReckon(EntityStatePdu, t)` implements IEEE 1278.1 algorithms 1 (static),
2–5 (world axes: FPW, RPW, RVW, FVW) and 6–9 (body axes: FPB, RPB, RVB, FVB).
Rotating body-axis algorithms integrate the position with the R1/R2
body-rate matrices; rotating algorithms turn the orientation by the angular
velocity. Unknown algorithm values are static.

### Interpretations

| Clause 28 leaves open | DisSystem does |
|---|---|
| Which weapon a received Fire PDU means | Sets `fired1`; the PDU names no weapon slot. |
| When Detonation and Collision PDUs are written | On writes of the fields that describe them. |
| Entity lifetime on the wire | CreateEntity before the first Entity State, RemoveEntity on stop. |

## UDP backend

`-DX3D_CPP_BUILD_DIS=ON` builds `x3d_dis_udp`: IEEE 1278.1 version 6 PDUs via
open-dis-cpp, UDP sockets via standalone asio. Both stay private to
`UdpDisNetwork.cpp`.

| Endpoint | Socket |
|---|---|
| Multicast address | Bound to the port, joins the group, loopback on. If the join fails and `multicastRelayHost` is set, exchanges unicast datagrams with the relay. |
| Broadcast address | Broadcast enabled. |
| Other address | Unicast to that host and port. |
| `rtpHeaderExpected` | Sends carry a 12-byte RTP header. Received datagrams with an RTP header are unwrapped and flagged either way. |

`decodePdu` rejects datagrams shorter than the counts they declare and PDU
types the DIS nodes do not read. TransmitterPdu sends as many zero
modulation-parameter and antenna-pattern records as the node's length fields
name, because the node carries no record contents.

## How it is tested

- `runtime/events/tests/dis_test.cpp` (`x3d_events_tests -tc="DIS*"`): axis
  change, Euler and dead-reckoning helpers, mode flags, the writer's PDUs and
  events, the reader with dead reckoning, events and timeout, a writer feeding
  a reader, the radio nodes, and DISEntityManager mapping and removal, over
  `LoopbackNetwork`.
- `runtime/io/dis/tests/udp_dis_network_test.cpp` (`x3d_dis_udp`, needs
  `-DX3D_CPP_BUILD_DIS=ON`): round trips for every PDU type, malformed
  datagrams, unicast, RTP and multicast sockets, and an EspduTransform writer
  feeding a reader through a real socket.

## Related specs and ADRs

- [ADR-0092: DIS network seam](../../explanation/decisions/0092-dis-network-seam.md)
- [Event cascade](event-cascade.md)
