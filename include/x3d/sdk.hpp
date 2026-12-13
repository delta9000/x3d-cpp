// Include this header and link x3d_cpp::sdk for the headless SDK surface.
// Simulation and extraction perform no resource I/O; embedders supply callbacks.
// Optional source-tree backends provide file/HTTP/FTP, stb fonts, and pl_mpeg;
// the AudioBackend seam has a dependency-free BuiltinDspBackend implementation.
// parseFile() and the default Inline/EXTERNPROTO resolvers can read local files.
// Inject both parse resolvers for a fully host-controlled resource boundary.
// See docs/wiki/reference/seam-matrix.md for interface stability.
//
// Canonical usage:
//   #include "x3d/sdk.hpp"
//   namespace sdk = x3d::sdk;
//   sdk::X3DDocument doc = sdk::parseFile("scene.x3dv");
//   sdk::X3DExecutionContext ctx;
//   ctx.buildSceneGraph(doc.scene);
//   ctx.buildFrom(doc.scene);
//   x3d::runtime::attachStandardRuntime(doc.scene, ctx);
//   sdk::SceneExtractor ex(ctx, doc.scene);
//   sdk::RenderDelta f0 = ex.fullSnapshot();          // upload f0.added
//   // each frame, with `now` = seconds since start (any monotonic clock):
//   while (running) { ctx.tick(now); auto d = ex.delta(); /* apply d */ }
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
