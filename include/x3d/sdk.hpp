// The whole headless SDK in one header. Link x3d_cpp::sdk.
//
//   #include "x3d/sdk.hpp"
//   namespace sdk = x3d::sdk;
//   auto session = sdk::RuntimeSession::create(sdk::parseFile("scene.x3dv"));
//   sdk::RenderDelta first = session->fullSnapshot();  // upload first.added
//   while (running) {
//     session->tick(now);                              // seconds, any monotonic clock
//     sdk::RenderDelta changes = session->delta();     // apply to the renderer
//   }
//
// To compile less, include one of the smaller headers: x3d/document.hpp (load,
// validate, write), x3d/extract.hpp (run and extract), x3d/session.hpp
// (RuntimeSession) or x3d/import.hpp (glTF and other model files).
//
// Ticking and extraction do no I/O of their own: the host supplies callbacks.
// Loading does: parseFile() and the default Inline and EXTERNPROTO resolvers
// read local files, so pass your own resolvers to control every read.
//
// Reference: docs/wiki/reference/runtime-session.md and
// docs/wiki/reference/subsystems/sdk-facade.md. Interface stability:
// docs/wiki/reference/seam-matrix.md.
#ifndef X3D_SDK_HPP
#define X3D_SDK_HPP

#include "x3d/import.hpp"
#include "x3d/session.hpp"

#include "GeometryBounds.hpp"
#include "HAnimIK.hpp"
#include "HAnimMass.hpp"
#include "HAnimNames.hpp"
#include "SceneBuilder.hpp"
#include "X3DCodecs.hpp"
#include "X3DRuntime.hpp"
#include "X3DVersionFit.hpp"

// Keep the concrete nodes available to umbrella consumers.
#include "x3d/nodes/BallJoint.hpp"
#include "x3d/nodes/CollidableOffset.hpp"
#include "x3d/nodes/CollidableShape.hpp"
#include "x3d/nodes/CollisionCollection.hpp"
#include "x3d/nodes/CollisionSensor.hpp"
#include "x3d/nodes/CollisionSpace.hpp"
#include "x3d/nodes/Contact.hpp"
#include "x3d/nodes/DoubleAxisHingeJoint.hpp"
#include "x3d/nodes/HAnimDisplacer.hpp"
#include "x3d/nodes/HAnimHumanoid.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/HAnimMotion.hpp"
#include "x3d/nodes/HAnimSegment.hpp"
#include "x3d/nodes/HAnimSite.hpp"
#include "x3d/nodes/MotorJoint.hpp"
#include "x3d/nodes/RigidBody.hpp"
#include "x3d/nodes/RigidBodyCollection.hpp"
#include "x3d/nodes/SingleAxisHingeJoint.hpp"
#include "x3d/nodes/SliderJoint.hpp"
#include "x3d/nodes/Text.hpp"
#include "x3d/nodes/UniversalJoint.hpp"

namespace x3d::sdk {

using x3d::runtime::collectRangeWarnings; ///< range-check a node graph (X3DDocument::rangeWarnings after a parse)
using x3d::core::X3DVersion;          ///< X3DNode::introducedIn(), FieldInfo::since
using x3d::runtime::parseX3DVersion;  ///< "4.1" -> X3DVersion{4, 1}
using x3d::runtime::requiredVersion;  ///< lowest version covering a Scene
using x3d::runtime::versionUsesAbove; ///< authored content newer than a version
using x3d::authoring::SceneBuilder; ///< checked scene construction (SceneBuilder.hpp)

using x3d::runtime::hanim::HAnimDiagnostic;
using x3d::runtime::hanim::HAnimName;
using x3d::runtime::hanim::IkJointRotation;
using x3d::runtime::hanim::IkOptions;
using x3d::runtime::hanim::solveJointChainIK; ///< §26.3.3 stiffness-weighted CCD
using x3d::runtime::hanim::humanoidMassProperties; ///< segment mass, centre and inertia
using x3d::runtime::hanim::MassProperties;
using x3d::runtime::hanim::massProperties;
using x3d::runtime::hanim::SegmentPlacement;
using x3d::runtime::hanim::standardJointNames;
using x3d::runtime::hanim::standardSegmentNames;
using x3d::runtime::hanim::standardSiteNames;
using x3d::runtime::hanim::validateHAnim;

} // namespace x3d::sdk

#endif // X3D_SDK_HPP
