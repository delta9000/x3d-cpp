# ParticleSystems — conformance

_Generated. Levels 1,2 · 10 nodes · profiles: Full._

| Node | Lvl | Exists | Extract | Behaves | Findings | Interfaces |
|------|-----|--------|---------|---------|----------|------------|
| BoundedPhysicsModel | 2 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, PRT-1, ROUTE-IO-ALIAS | X3DParticlePhysicsModelNode |
| ConeEmitter | 1 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, PRT-1, ROUTE-IO-ALIAS | X3DParticleEmitterNode |
| ExplosionEmitter | 1 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, PRT-1, ROUTE-IO-ALIAS | X3DParticleEmitterNode |
| ForcePhysicsModel | 1 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, PRT-1, ROUTE-IO-ALIAS | X3DParticlePhysicsModelNode |
| ParticleSystem | 2 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, PRT-1, PS-ITEM-REMOVED-ON-CHILD-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DBoundedObject, X3DChildNode, X3DShapeNode |
| PointEmitter | 1 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, PRT-1, ROUTE-IO-ALIAS | X3DParticleEmitterNode |
| PolylineEmitter | 1 | ✓ | — | — | EVT-GEOMETRY-SET-INPUTS, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, PRT-1, ROUTE-IO-ALIAS | X3DParticleEmitterNode |
| SurfaceEmitter | 2 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, PRT-1, ROUTE-IO-ALIAS | X3DParticleEmitterNode |
| VolumeEmitter | 2 | ✓ | — | — | EVT-GEOMETRY-SET-INPUTS, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, PRT-1, ROUTE-IO-ALIAS | X3DParticleEmitterNode |
| WindPhysicsModel | 1 | ✓ | — | — | META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, PRT-1, ROUTE-IO-ALIAS | X3DParticlePhysicsModelNode |

## Findings

- **PRT-1** [major/FIXED] — §40.4: ParticleSystems simulated after each tick's cascade (every emitter and physics model, ramps, isActive); each system is a RenderItem whose live particles renderers read as a ParticleFrame or an expanded mesh.
  - WIRED (2026-12-03): ParticleSystemSim (attached by attachStandardRuntime) steps every ParticleSystem in a post-cascade hook with sub-steps of at most 1/60 s. Fields read: enabled (FALSE clears, TRUE restarts), createParticles, maxParticles (oldest trimmed), particleLifetime, lifetimeVariation, particleSize, colorRamp/colorKey (HSV, by age), texCoordRamp/texCoordKey (stepped; 4 per key for QUAD/TRIANGLE, 2 for LINE), emitter, physics, geometryType, geometry; isActive posted. Emitters: on, speed, variation (speed, mass, surfaceArea), mass, surfaceArea; Point and Cone position/direction/angle; Explosion fires maxParticles once per restart; Polyline coord/coordIndex/direction; Surface area-weighted with the normal (non-solid emits from either side); Volume coord/coordIndex/direction/internal with containment. Physics: Force (force/mass), Wind (speed, gustiness, turbulence, direction; pressure 0.64615 speed^2 x surfaceArea), Bounded (reflection off geometry); every model has enabled. SceneExtractor emits one RenderItem per ParticleSystem (RenderItem::particles); particleFrame and particleMesh (POINT, LINE, QUAD, TRIANGLE, SPRITE, GEOMETRY; Material overrides the colour ramp). §40.2.5: QUAD/TRIANGLE/GEOMETRY particles are hit by pointer picking, pick sensors (pickTarget, reported as the system) and viewer collision; POINT/SPRITE/LINE are not. Interpretations (local frame, emission rate maxParticles/particleLifetime, variation targets, ramp keys in seconds of age) are on the Particle systems page. Bounds are the live particles' extent, refreshed each tick.
- **PROTO-INSTANCE-IS-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.8: All four writers retain IS mappings on nested prototype instances.
- **PROTO-EMPTY-OVERRIDE-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.10: JSON and Classic writers retain explicit NULL and empty MFNode prototype overrides.
- **EVT-GEOMETRY-SET-INPUTS** [major/FIXED] — §4.4.2.2, 13.3.4, 13.3.5, 13.3.6: An event to an inputOnly set_xxx field that stands beside an initializeOnly xxx field (Extrusion set_spine, ElevationGrid set_height, IndexedFaceSet set_coordIndex and 15 more) changed nothing.
  - The generated setter of such an input stores nothing. EventCascade::deliver now writes the value to the initializeOnly field of the same type and reports that field to the cascade observer, so the mesh is rebuilt (replaceInitialValue in X3DEventCascade.hpp). Tests: events_misc_test.cpp "set_ input replaces its initializeOnly field", tests/scenes/Geometry3D/extrusion and elevation-grid.
- **PS-ITEM-REMOVED-ON-CHILD-WRITE** [major/FIXED] — §40.4.5: Writing a field of a ParticleSystem's emitter or physics model removed the system's render item while it had no live particle.
  - SceneExtractor::refreshGeometry keeps a particle placement whose mesh is empty. Tests: tests/scenes/ParticleSystems.

