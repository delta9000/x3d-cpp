### Fixed

- Bodies collide with a CollidableShape that no RigidBody holds, such as a
  ground plane, when the `collider` or a CollisionSensor lists it beside them,
  and a CollisionSensor reports the contact.
- Bodies held together by a joint no longer collide with each other, which
  could throw them apart where their shapes touch.
