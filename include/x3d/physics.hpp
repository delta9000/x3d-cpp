// Include this header and link x3d_cpp::physics_jolt for the Jolt rigid-body
// engine (§37). Installed only by a build with X3D_CPP_BUILD_PHYSICS=ON.
//
//   #include "x3d/physics.hpp"
//   sdk::SessionOptions options;
//   options.physics.backend = sdk::makeJoltBackend();
//   auto session = sdk::RuntimeSession::create(sdk::parseFile("scene.x3d"),
//                                              std::move(options));
//   // each frame: session->tick(now); session->delta();
//   // body state: session->physics()->bodyState(body)
#ifndef X3D_PHYSICS_HPP
#define X3D_PHYSICS_HPP

#include "x3d/sdk.hpp"

#include "JoltBackend.hpp"

#include <memory>

namespace x3d::sdk {

using x3d::runtime::JoltBackend;
using x3d::runtime::JoltOptions; ///< worker threads and per-world body capacity

/// A Jolt engine for SessionOptions::physics.backend.
inline std::shared_ptr<PhysicsBackend> makeJoltBackend(const JoltOptions &options = {}) {
  return std::make_shared<JoltBackend>(options);
}

} // namespace x3d::sdk

#endif // X3D_PHYSICS_HPP
