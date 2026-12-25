// Fetched by the runtime through the page's resource handler (X3D_RESOURCE_KIND_SCRIPT).
var orbits = [
  { r: 3.0, tilt: 0.0, speed: 1, phase: 0 },
  { r: 4.2, tilt: 0.5, speed: -0.6, phase: 2 },
  { r: 5.4, tilt: -0.35, speed: 0.4, phase: 4 }
];
function at(o, f) {
  var a = o.phase + f * 2 * Math.PI * o.speed * 3;
  var x = o.r * Math.cos(a), z = o.r * Math.sin(a);
  return new SFVec3f(x, z * Math.sin(o.tilt), z * Math.cos(o.tilt));
}
function set_fraction(f) {
  a_changed = at(orbits[0], f);
  b_changed = at(orbits[1], f);
  c_changed = at(orbits[2], f);
}
