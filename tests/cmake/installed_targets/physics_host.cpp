// Installed-package check for x3d_cpp::physics_jolt: a RuntimeSession with the
// Jolt backend drops a body, and its routed Transform follows.
#include "x3d/physics.hpp"

#include <cstdio>

int main() {
  namespace sdk = x3d::sdk;
  sdk::SessionOptions options;
  options.physics.backend = sdk::makeJoltBackend();
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(
          "<X3D profile='Full' version='4.0'><Scene>"
          "<Transform DEF='T' translation='0 5 0'><Shape><Sphere/></Shape></Transform>"
          "<RigidBodyCollection><RigidBody DEF='B' containerField='bodies' position='0 5 0'>"
          "<CollidableShape containerField='geometry'><Shape><Sphere/></Shape></CollidableShape>"
          "</RigidBody></RigidBodyCollection>"
          "<ROUTE fromNode='B' fromField='position' toNode='T' toField='translation'/>"
          "</Scene></X3D>",
          sdk::Encoding::XML),
      std::move(options));
  if (!session->physics()) return std::puts("no PhysicsSystem attached"), 1;
  for (int i = 0; i <= 30; ++i) session->tick(i / 60.0);
  const auto transform = session->scene().resolve("T");
  const auto y = transform ? sdk::readField<x3d::core::SFVec3f>(*transform, "translation")
                           : std::nullopt;
  if (!y || !(y->y < 5.0f)) return std::puts("the routed Transform did not fall"), 1;
  std::printf("physics_host: body fell to y=%.3f\n", y->y);
  return 0;
}
