// Own the document, execution context and extractor with x3d_cpp::sdk.
#ifndef X3D_SDK_SESSION_HPP
#define X3D_SDK_SESSION_HPP

#include "x3d/extract.hpp"

#include "FieldValue.hpp"
#include "FieldValueIO.hpp"
#include "NodePath.hpp"
#include "RuntimeSession.hpp"
#include "SaiContext.hpp"
#include "ScriptEngine.hpp"
#include "ScriptSystem.hpp"

namespace x3d::sdk {

// Session — the recommended entry point
// Owns the document, context and extractor, and wires the standard runtime.
// The context and extractor cannot outlive the owned scene.
//
//   auto session = sdk::RuntimeSession::create(sdk::parseFile("scene.x3dv"));
//   sdk::RenderDelta f0 = session->fullSnapshot();     // upload f0.added
//   while (running) { session->tick(now); auto d = session->delta(); }
using x3d::runtime::RuntimeSession;
using x3d::runtime::SessionOptions;
using x3d::runtime::PhysicsOptions;  ///< SessionOptions::physics: engine and step clock
using x3d::runtime::ScriptOptions;   ///< SessionOptions::scripts: engines, Browser identity, fetch, scene factory
using x3d::runtime::PhysicsBackend;  ///< §37 engine seam (x3d/physics.hpp ships Jolt)
using x3d::runtime::PhysicsSystem;   ///< RuntimeSession::physics()
using x3d::runtime::BodyState;       ///< PhysicsSystem::bodyState()
using x3d::runtime::InteractionOptions;
using x3d::runtime::InteractionTargets;
using x3d::runtime::AnchorActivation;
using x3d::runtime::AnchorActivationHandler;
using x3d::runtime::AnchorCandidateHandler;
using x3d::runtime::PickHit;
using x3d::runtime::PickHits;
using x3d::runtime::PickPathStep;
using x3d::runtime::NodeId;       ///< generation-checked node identity (idOf/nodeById)
using x3d::runtime::NodePath;     ///< a node's name or position (pathOf/findByPath)
using x3d::runtime::NodePathStep;
using x3d::runtime::FieldValue;     ///< one typed value for every field type
using x3d::runtime::readFieldValue;
using x3d::runtime::findField;      ///< a node's reflected field by X3D name, or null
using x3d::codec::parseFieldValue;  ///< strict text -> FieldValue
using x3d::codec::formatFieldValue;
using x3d::codec::FieldValueParse;

// Geospatial worlds retain a constructor-fixed projection through
// SessionOptions::geoProjection or X3DExecutionContext(fields, projection).
// Pure helpers require an explicit projection reference; use
// runtime::geo::builtinProjection() for standalone built-in conversions
// (ADR-0058).

// Script / SAI
// ScriptEngine backend contract: ADR-0022.
// Bind a parsed scene with X3DExecutionContext(doc.scene.authorFields), or let
// an untouched default context bind once at its first scene build. Register
// author fields through that owner and use effectiveFields(node, store).
// ScriptSystem/SaiContext use the bound context; no process-global store exists.
// See ADR-0057 for author-field ownership.
using x3d::runtime::ScriptEngine;
using x3d::runtime::ScriptSystem;
using x3d::runtime::SaiContext;
using x3d::runtime::ScriptHandle; ///< 0 == kInvalidScriptHandle
using x3d::runtime::kInvalidScriptHandle;

} // namespace x3d::sdk

#endif // X3D_SDK_SESSION_HPP
