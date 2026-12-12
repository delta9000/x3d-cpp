#include "x3d/x3d_c.h"

#if defined(X3D_HAVE_PHYSICS)
#include "c_api_internal.hpp"
#include "x3d/physics.hpp"

namespace x3d::c_api {

void configurePhysics(sdk::SessionOptions &options, const x3d_session_options *opts) {
  if (!hasOption(opts, offsetof(x3d_session_options, disable_physics), sizeof(uint8_t)) ||
      !opts->disable_physics)
    options.physics.backend = sdk::makeJoltBackend();
}

} // namespace x3d::c_api
#endif

extern "C" {

const char *x3d_physics_backend(void) {
#if defined(X3D_HAVE_PHYSICS)
  return "jolt";
#else
  return nullptr;
#endif
}

} // extern "C"
