---
title: Distributed Interactive Simulation
summary: How the X3D §28 DIS nodes read and write IEEE 1278.1 PDUs through a host network seam, dead-reckon remote entities and manage entities by type.
tags: [subsystem, events, dis, network]
updated: 2026-12-29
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
| `runtime/events/DisSystem.hpp`, `runtime/events/DisSystem.cpp` | `DisSystem` |
| `runtime/events/X3DSceneBridge.cpp` | `attachDis`, called by `attachStandardRuntime` |
| `runtime/extract/RuntimeSession.hpp` | `SessionOptions::disNetwork` |
| `runtime/scene/TransformSystem.cpp` | `EspduTransform` as a transform, with the geocentric frame of `geoCoords` |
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
| Coordinates | PDU locations, velocities and accelerations are in DIS axes: X3D (x, y, z) is DIS (x, −z, y). Orientation is DIS Euler psi, theta, phi. `antennaLocation` and `relativeAntennaLocation` of TransmitterPdu are in DIS axes in the node too, and pass unchanged. |
| Timestamp | Written PDUs carry the DIS relative timestamp of the scene time (units of 3600/(2³¹−1) s past the hour, low bit 0). A received PDU's timestamp, absolute or relative, becomes `Received::pduTime` by `dis::pduSceneTime`: its seconds past the hour, placed in the local hour nearest its arrival. |
| Articulation | `ArticulationParameter::bits` is the record's 64-bit value field as on the wire. An articulated part (designator 0) holds a 32-bit float then 32 zero bits; `value()` and `setValue()` read and write it, and `sanitize` zeroes a non-finite one. An attached part (designator 1) holds an entity type, passed through unchanged. X3D's articulation fields are SFFloat/MFFloat, so DisSystem reads and writes every record as an articulated-part float. |
| No network | Every node behaves as standAlone: it reports its mode flags and sends nothing. |
| `LoopbackNetwork` | In-process: every channel on an address and port receives what any channel there sends, its own sends included. `inject` delivers a PDU as from a remote host; `sent` lists what was sent. |

C hosts allow addresses with [`dis_handler`](../c-api/services.md#dis). C++ hosts pass the network as
`SessionOptions::disNetwork`, or call
`DisSystem::setNetwork`, which reopens every endpoint on the next tick; writers
send CreateEntity again on the new network.

### Options

`SessionOptions::disOptions` (or `DisSystem::setOptions`) takes a `DisOptions`:

| Field | Default | Meaning |
|---|---|---|
| `entityTimeout` | 12 s | Silence before an entity is inactive and a manager removes it. IEEE 1278.1 times out at 12 s (2.4 Entity State heartbeats of 5 s); clause 28 quotes 5 s and allows another value, and 5 s would drop a stationary entity between heartbeats. |
| `exercise` | 1 | Exercise ID of written PDUs. |
| `filterExercise` | false | Read only PDUs of `exercise`. |
| `maxEntities` | 1024 | Entities one DISEntityManager holds, waiting ones included; new IDs beyond it are dropped until room frees. |
| `maxNewEntities` | 16 | Entities one DISEntityManager creates per tick, since each can load a model. The rest wait with their newest Entity State, and are dropped after `entityTimeout` without another. |
| `maxLog` | 4096 | PDUs buffered per endpoint for readers; a slow reader loses the oldest. |

### Untrusted input

| Input | Handling |
|---|---|
| Numbers | `dis::sanitize` zeroes NaN and infinity, and clamps locations and ranges to ±10¹² m (`kMaxNetworkDistance`) and velocities, accelerations and angular velocities to ±10⁹ in SI units (`kMaxNetworkRate`), so no float field computed from them overflows. |
| PDUs for nobody | An endpoint buffers only PDUs that a node reads, judged by the node's IDs when the PDU arrives. A flood for other entities cannot push out this scene's PDUs. |
| Transmitter antenna pattern and modulation octets | Dropped on arrival: no X3D field holds them, and they can take 64 KB per PDU. |
| Work per tick | Each reader looks its PDUs up by ID instead of scanning the buffer. A DISEntityManager reads once per tick, however often the tick updates the systems. |

`DisSystem::bufferedPdus` reports what the endpoints hold.

## Node behaviour

| Node / mode | Behaviour |
|---|---|
| All PDU nodes | `networkMode` sets `isStandAlone`, `isNetworkReader`, `isNetworkWriter`. While `enabled` is FALSE a node sends and reads nothing and is inactive; an `EspduTransform` writer retires its entity as when it stops writing, and creates it again when enabled. |
| Reader | Accepts PDUs for its `siteID`/`applicationID`/`entityID` (plus `radioID` for radios). Applies them every `readInterval` (0 disables reading and holds nothing), posts every PDU field, `timestamp` (the PDU's header timestamp as `pduTime`; a DISEntityManager's new entity reports its first PDU's), `isActive` and `isRtpHeaderHeard`. `timestamp` and `isRtpHeaderHeard` report the newest PDU of a read. Of the Entity States buffered between reads only the newest applies; Fire, Detonation and Collision apply in order. Inactive after `entityTimeout` with no PDU, or on an Entity State whose appearance is deactivated (bit 23); an inactive entity is no longer dead-reckoned. |
| `EspduTransform` reader | Entity State fields set translation, rotation, velocities, type, marking and articulation (with `articulationParameterValueN_changed`). Between PDUs the transform is dead-reckoned with the PDU's algorithm from its arrival time. Fire PDUs from the entity set `fired1`, `firedTime`, munition fields, `firingRange` and `munitionEndPoint` (along the velocity, at the range); Detonation PDUs set `isDetonated`, `detonateTime`, `detonationResult` and locations; Collision PDUs set `isCollided`, `collideTime`, `collisionType` and the colliding entity in `eventSiteID`/`eventApplicationID`/`eventEntityID`, as Fire and Detonation do with their target. |
| `EspduTransform` writer | Sends CreateEntity, Entity State, Fire, Detonation, Collision and RemoveEntity. See [What an EspduTransform writes](#what-an-espdutransform-writes). |
| Radio nodes | `TransmitterPdu`, `ReceiverPdu` and `SignalPdu` read or write their PDU with every field the node has. `frequency` is SFInt32, so a received frequency above 2³¹−1 Hz saturates. |
| `whichGeometry` | The radio nodes have no geometry of their own. `SceneExtractor::disPduVisuals()` lists each displayed placement whose `whichGeometry` is not −1, with its world frame and bounding box; non-zero `geoCoords` move that frame onto the globe in the node's `geoSystem` (the tangent frame, as for EspduTransform); the host draws a text trace for 0, its default PDU geometry for 1, and its own states for higher values. |
| `DISEntityManager` | Hears Entity State PDUs for its `siteID`/`applicationID` (0 matches any) and keeps an `EspduTransform` for each entity. See [Entities of a DISEntityManager](#entities-of-a-disentitymanager). |
| Transform | `EspduTransform` composes like `Transform`. Non-zero `geoCoords` place it in the geocentric tangent frame at that point. |

### Entities of a DISEntityManager

| Event | Effect |
|---|---|
| An entity not heard before | Creates a reader `EspduTransform` with every field of its first Entity State and posts it on `addedEntities`. At most `maxEntities`, and `maxNewEntities` per tick |
| Its model | An `Inline` of the most specific matching `DISEntityTypeMapping` url (0 fields are wildcards), under that mapping's `load`, `autoRefresh` and `autoRefreshTimeLimit` |
| A RemoveEntity naming it as the receiving entity, a deactivated appearance, or a timeout | Posts it on `removedEntities` |

PDUs apply in the order heard, so an entity removed and heard again in one read comes back. A removed
entity's model is freed once nothing else holds it ([Inline release](inline-expand.md#removed-inlines)).

### What an EspduTransform writes

| When | PDU |
|---|---|
| It starts writing | CreateEntity |
| Every `writeInterval` (0 disables) | Entity State, with angular velocity from the rotation change since the last write |
| `fired1` or `fired2` becomes TRUE | Fire. X3D has no munition speed, so the velocity points from `munitionStartPoint` to `munitionEndPoint` with that distance as its magnitude |
| `detonationResult` or `detonationLocation` is written | Detonation |
| `collisionType` is written | Collision. X3D has no collision mass or contact point, so those go out as zero |
| It stops writing, turns reader or leaves the scene | Entity State with the deactivated appearance bit, then RemoveEntity |

Each Fire, Detonation and Collision increments `eventNumber`.

`set_articulationParameterValue0`–`7` store the value, increment its change indicator and post
`articulationParameterValueN_changed`. `articulationParameterCount` is clamped to 0–255, the PDU's
8-bit count.

### Coordinates

| EspduTransform | DIS location and orientation |
|---|---|
| `geoCoords` zero | The §28.3.3 axis change: X3D (x, y, z) is DIS (x, −z, y). |
| `geoCoords` set | Geocentric (WGS84 earth-fixed) metres, as real exercises use: `geoCoords` (in the node's `geoSystem`) plus `translation` along the local east, up and south axes. Orientation, velocities and event locations use the same tangent frame. A reader keeps `translation` relative to its `geoCoords`, so a float field holds centimetre precision near the anchor. An entity that a `DISEntityManager` adds is anchored where it was first heard; 10,000 km from there it is drawn a few metres off. |
| Created by a DISEntityManager | An entity first heard more than 1000 km from the origin gets `geoSystem` "GC" and `geoCoords` at that location, with `translation` relative to it. Nearer entities use the axis change. |

### Dead reckoning

`deadReckon(EntityStatePdu, t)` implements IEEE 1278.1 algorithms 1 (static),
2–5 (world axes: FPW, RPW, RVW, FVW) and 6–9 (body axes: FPB, RPB, RVB, FVB).
Fixed body-axis algorithms (FPB, FVB) move along the initial body axes, as
"linear motion without rotation". Rotating body-axis algorithms (RPB, RVB)
integrate the position with the R1/R2 body-rate matrices, switching to their
Taylor series when the turn |ω|t is below 0.01, where the closed forms lose
precision. Rotating algorithms turn the orientation by the angular velocity.
Unknown algorithm values are static.

### Interpretations

| Clause 28 leaves open | DisSystem does |
|---|---|
| Which weapon a received Fire PDU means | Sets `fired1`; the PDU names no weapon slot. |
| When Detonation and Collision PDUs are written | On writes of the fields that describe them. |
| Entity lifetime on the wire | CreateEntity before the first Entity State; on stop a deactivated Entity State, then RemoveEntity. |
| How long an entity lives without PDUs | `entityTimeout`, 12 s by default. |
| What `timestamp` reports | The received PDU's header timestamp on the local clock (`pduSceneTime`). The 28.2.3 text says the arrival time on the local system clock; the Web3D X3D tooltip says the PDU's timestamp converted to SFTime. Dead reckoning and `entityTimeout` run from arrival. |

## UDP backend

`-DX3D_CPP_BUILD_DIS=ON` builds `x3d_dis_udp`: IEEE 1278.1 version 6 PDUs via
open-dis-cpp, UDP sockets via standalone asio. Both stay private to
`UdpDisNetwork.cpp`.

| Endpoint | Socket |
|---|---|
| Multicast address | Bound to the port, joins the group, loopback on. If the join fails and `multicastRelayHost` is set, exchanges unicast datagrams with the relay. |
| macOS Local Network permission | macOS drops multicast and broadcast sends, without an error to the host, from a program the user has not allowed under Privacy & Security > Local Network. Loopback works. |
| Broadcast address | Broadcast enabled. |
| Other address | Unicast to that host and port. |
| `rtpHeaderExpected` | Sends carry a 12-byte RTP header. Received datagrams with an RTP header (CSRCs and extension included, `rtpHeaderLength`) are unwrapped and flagged either way. |
| Port sharing | `SO_REUSEADDR`; on BSD and macOS also `SO_REUSEPORT`, which Linux does not need and would use to split unicast datagrams between sockets. |
| Addresses | A numeric address is used directly; a host name resolves once when the endpoint opens. |
| Send errors | Treated as a lost datagram (UDP is best effort); nothing is reported. |

`decodePdu` rejects datagrams shorter than the lengths they declare, PDU types the DIS nodes do not
read, and anything open-dis fails to unmarshal. It applies `dis::sanitize`, and decodes only the
bytes a PDU declares, not the rest of the datagram. A receive takes at most 1024 datagrams.

| Field | Rule |
|---|---|
| Transmitter modulation parameters and antenna pattern | Octets, as IEEE 1278.1 lays them out. open-dis models them as 12-byte records, so the backend handles them itself. A writer with only the X3D length fields sends that many zero octets |
| Articulation parameter values | 64-bit fields whose layout depends on the designator. open-dis models them as a double, so the backend writes and reads the 8 octets itself |
| Articulation records of Entity State and Detonation | Read by the backend, because open-dis takes their 8-bit count as signed and loses 128 records or more |
| Signal data length and sample count | Unsigned 16-bit. A sample rate above 2³¹−1 saturates |
| Signal data | Pads to a 32-bit boundary, outside `dataLength` |
| Frequency | Outside 0 to 1.8·10¹⁹ Hz it saturates |

## How it is tested

- Spec models `EntityWriter`, `EntityReader`, `EntityArrivals`, their
  `Geocentric` counterparts with `geoCoords`,
  `TransmitterRadio`, `ReceiverRadio` and `SignalRadio`
  ([rules](../spec-models/rules.md)): random scenes and PDUs compared, tick by
  tick, with predictions from the clause and the IEEE 1278.1 formulas. The runner
  supplies the network ([runner output](../scene-suite.md#runner-output)).
- `runtime/events/tests/dis_test.cpp` (`x3d_events_tests -tc="DIS*"`): axis
  change, Euler and dead-reckoning helpers, received timestamps across the
  hour, mode flags, the writer's PDUs and
  events, the reader with dead reckoning, events and timeout, a writer feeding
  a reader, the radio nodes, DISEntityManager mapping and removal, buffer
  limits, the entity cap, the exercise filter, deactivated appearance, a
  writer's retirement, geocentric writers, readers and managed entities,
  non-finite and huge input, floods for other entities, creation limits,
  small-turn body-axis dead reckoning, over
  `LoopbackNetwork`.
- `runtime/io/dis/tests/udp_dis_network_test.cpp` (`x3d_dis_udp`, needs
  `-DX3D_CPP_BUILD_DIS=ON`): round trips for every PDU type, the exact
  articulation record octets of Entity State and Detonation PDUs (a round trip
  alone cannot catch a codec that agrees with itself), malformed
  datagrams, a hand-built Transmitter PDU with octet lengths, clamped and
  zeroed numbers, 128 and more articulation records, unsigned Signal lengths,
  RTP header lengths, unicast, RTP and multicast sockets, and
  an EspduTransform writer feeding a reader through a real socket.
- `x3d_dis_fuzz` ([fuzz gates](../build-and-tasks.md#sanitizer-and-fuzz-gates-bld-2)):
  datagrams through the decoder into a scene; each decoded PDU must survive a
  round trip and every transform must stay finite.

## Related specs and ADRs

- [ADR-0092: DIS network seam](../../explanation/decisions/0092-dis-network-seam.md)
- [Event cascade](event-cascade.md)
