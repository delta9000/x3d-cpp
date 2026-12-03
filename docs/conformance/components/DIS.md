# DIS — conformance

_Generated. Levels 1,2 · 6 nodes · profiles: Full._

| Node | Lvl | Exists | Extract | Behaves | Findings | Interfaces |
|------|-----|--------|---------|---------|----------|------------|
| DISEntityManager | 2 | ✓ | — | ? | META-EXTENDED-ATTRIBUTES-WRITE, NSN-10, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS | X3DChildNode |
| DISEntityTypeMapping | 2 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, NSN-10, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, REQ-FTP, ROUTE-IO-ALIAS | X3DChildNode, X3DInfoNode, X3DUrlObject |
| EspduTransform | 1 | ✓ | — | ? | DIS-ARTICULATION-OUTPUTS, GRP-ADDCHILDREN, META-EXTENDED-ATTRIBUTES-WRITE, NSN-10, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS | X3DBoundedObject, X3DChildNode, X3DGroupingNode, X3DNetworkSensorNode, X3DSensorNode |
| ReceiverPdu | 1 | ✓ | — | ? | META-EXTENDED-ATTRIBUTES-WRITE, NSN-10, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS | X3DBoundedObject, X3DChildNode, X3DNetworkSensorNode, X3DSensorNode |
| SignalPdu | 1 | ✓ | — | ? | META-EXTENDED-ATTRIBUTES-WRITE, NSN-10, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS | X3DBoundedObject, X3DChildNode, X3DNetworkSensorNode, X3DSensorNode |
| TransmitterPdu | 1 | ✓ | — | ? | META-EXTENDED-ATTRIBUTES-WRITE, NSN-10, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS | X3DBoundedObject, X3DChildNode, X3DNetworkSensorNode, X3DSensorNode |

## Findings

- **NSN-10** [major/FIXED] — §28.2.3, 28.3: DIS nodes read and write PDUs through a dis::Network seam per networkMode, dead-reckon remote entities, and DISEntityManager adds and removes entities by type mapping.
  - WIRED (2026-12-03): DisSystem (attached by attachStandardRuntime; network from SessionOptions::disNetwork or DisSystem::setNetwork) opens one dis::Channel per address/port/relay/RTP endpoint. networkMode sets isStandAlone/isNetworkReader/isNetworkWriter. Readers match siteID/applicationID/entityID (plus radioID for radios), post every PDU field, isActive, timestamp and isRtpHeaderHeard, dead-reckon EspduTransform between Entity State PDUs (IEEE 1278.1 algorithms 1-9), honour readInterval (0 disables), dead-reckon from each PDU's arrival, and go inactive after DisOptions::entityTimeout (12 s, IEEE 1278.1's 2.4 heartbeats; 28.2.3 quotes 5 s and allows another value) or on a deactivated appearance. Writers send CreateEntity on start, Entity State every writeInterval (angular velocity from the rotation change), Fire on fired1/fired2, Detonation on detonationResult/detonationLocation writes, Collision on collisionType writes, a deactivated Entity State and RemoveEntity on stop; set_articulationParameterValue0-7 update the array and change indicators. TransmitterPdu/ReceiverPdu/SignalPdu read and write their PDUs. DISEntityManager filters by siteID/applicationID, creates a reader EspduTransform holding an Inline of the most specific DISEntityTypeMapping (0 is a wildcard), and posts addedEntities and removedEntities on RemoveEntity (by receiving entity), deactivated appearance or timeout, creating at most DisOptions::maxEntities. Non-zero geoCoords switch an EspduTransform to geocentric DIS coordinates. EspduTransform is a transform (geoCoords apply a geocentric tangent frame). Axes follow 28.3.3 (X3D (x, y, z) is DIS (x, -z, y)). The optional X3D_CPP_BUILD_DIS backend (open-dis-cpp v6 PDUs, asio UDP) provides unicast, broadcast, multicast with relay fallback and RTP headers. Interpretations: a received Fire PDU sets fired1 (the PDU names no weapon slot). Tests: dis_test, udp_dis_network_test (ADR-0092).
- **PROTO-INSTANCE-IS-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.8: All four writers retain IS mappings on nested prototype instances.
- **PROTO-EMPTY-OVERRIDE-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.10: JSON and Classic writers retain explicit NULL and empty MFNode prototype overrides.
- **DIS-ARTICULATION-OUTPUTS** [minor/FIXED] — §28.3.3: set_articulationParameterValueN stored the value and sent no articulationParameterValueN_changed event.
  - DisSystem::setArticulation posts the matching output. Test: tests/scenes/DIS/espdu-transform.

