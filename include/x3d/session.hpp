// RuntimeSession: one object that loads, runs and extracts a scene.
// Include this header and link x3d_cpp::sdk.
#ifndef X3D_SDK_SESSION_HPP
#define X3D_SDK_SESSION_HPP

#include "x3d/extract.hpp"

#include "BrowserHooks.hpp"
#include "DisSystem.hpp"
#include "FieldValue.hpp"
#include "FieldValueIO.hpp"
#include "ManagedChildren.hpp"
#include "NavigationSystem.hpp"
#include "NodePath.hpp"
#include "RuntimeSession.hpp"
#include "SaiContext.hpp"
#include "SceneFragment.hpp"
#include "SessionView.hpp"
#include "ScriptEngine.hpp"
#include "ScriptSystem.hpp"

namespace x3d::sdk {

// ── Session ─────────────────────────────────────────────────────────────────
// The recommended entry point. It owns the document, context and extractor,
// which refer to each other, and attaches the standard runtime.
//
//   auto session = sdk::RuntimeSession::create(sdk::parseFile("scene.x3dv"));
//   sdk::RenderDelta first = session->fullSnapshot();  // upload first.added
//   while (running) {
//     session->tick(now);                              // seconds
//     sdk::RenderDelta changes = session->delta();     // apply to the renderer
//   }
using x3d::runtime::RuntimeSession;
using x3d::runtime::SessionOptions;
using x3d::runtime::ManagedChildren; ///< children that follow a changing list, such as 3D Tiles
using x3d::runtime::OutlineRow;       ///< a line of RuntimeSession::outline
using x3d::runtime::SceneOutline;
using x3d::runtime::PhysicsOptions; ///< SessionOptions::physics: engine and step clock
using x3d::runtime::ScriptOptions;  ///< SessionOptions::scripts: engines, Browser identity, fetch, scene factory
using x3d::runtime::DisOptions;     ///< SessionOptions::disOptions

// ── Pointer, Anchors and navigation ─────────────────────────────────────────
using x3d::runtime::InteractionTargets; ///< the sensors and Anchor under a pick
using x3d::runtime::AnchorActivation;
using x3d::runtime::AnchorActivationHandler;
using x3d::runtime::AnchorCandidateHandler;
using x3d::runtime::PickHit;
using x3d::runtime::PickHits;
using x3d::runtime::PickPathStep;
// Press what a picture shows, without a window: sessionView gives a camera, and
// aimAtNode or aimAtPoint the pointer for setPointer.
using x3d::runtime::PointerAim;
using x3d::runtime::PointerBearing;
using x3d::runtime::SessionView;
using x3d::runtime::ViewRequest;
using x3d::runtime::aimAtNode;
using x3d::runtime::aimAtPoint;
using x3d::runtime::describeProblem; ///< the sentence for PointerAim::problem
using x3d::runtime::findViewpoint;
using x3d::runtime::pointerAt;
using x3d::runtime::sessionView;
using x3d::runtime::setPointer;
using x3d::runtime::NavigationSystem;  ///< RuntimeSession::navigation()
using x3d::runtime::NavigationMode;
using x3d::runtime::navigationModeBit; ///< a mode's bit in NavigationState::offered

// ── Nodes and field values ──────────────────────────────────────────────────
using x3d::runtime::NodeId;   ///< generation-checked node identity (idOf/nodeById)
using x3d::runtime::NodePath; ///< a node's name or position (pathOf/findByPath)
using x3d::runtime::NodePathStep;
using x3d::runtime::formatNodePath;
using x3d::runtime::parseNodePath;
using x3d::runtime::FieldValue; ///< one typed value for every field type
using x3d::runtime::readFieldValue;
using x3d::runtime::findField;     ///< a node's reflected field by X3D name, or null
using x3d::codec::parseFieldValue; ///< strict text -> FieldValue
using x3d::codec::formatFieldValue;
using x3d::codec::FieldValueParse;
using x3d::runtime::SceneEditError; ///< why insertNode() and its siblings refused an edit

// ── Scene edits in a batch ──────────────────────────────────────────────────
using x3d::runtime::SceneEdit;        ///< one edit of RuntimeSession::editScene()
using x3d::runtime::SceneEditStep;    ///< a place that a batch takes or leaves
using x3d::runtime::SceneEditCheck;   ///< refuses a batch by throwing
using x3d::runtime::NodeSlot;         ///< a parent, field and index
using x3d::runtime::SceneTextProblem; ///< what createNodes() left out of its text
using x3d::runtime::AuthoredScene;    ///< RuntimeSession::authored()
using x3d::runtime::NodePlace;        ///< AuthoredScene::placeOf()
using x3d::runtime::SceneTreeRow;     ///< a line of AuthoredScene::tree()
using x3d::runtime::SceneRoute;       ///< an entry of AuthoredScene::routes()

// ── Physics ─────────────────────────────────────────────────────────────────
using x3d::runtime::PhysicsBackend; ///< §37 engine seam (x3d/physics.hpp ships Jolt)
using x3d::runtime::PhysicsSystem;  ///< RuntimeSession::physics()
using x3d::runtime::BodyContact;    ///< PhysicsSystem::contacts()
using x3d::runtime::BodyState;      ///< PhysicsSystem::bodyState()

// ── Scripts ─────────────────────────────────────────────────────────────────
// A session with ScriptOptions::engines runs every Script node. ScriptEngine is
// the contract for a language backend (ADR-0022). Author-declared fields belong
// to the context, so read and write them through it (ADR-0057).
using x3d::runtime::ScriptEngine;
using x3d::runtime::ScriptSystem;   ///< RuntimeSession::scripts()
using x3d::runtime::BrowserState;        ///< SessionOptions::browser, what Scripts read through Browser
using x3d::runtime::BrowserProperty;     ///< an entry of BrowserState::renderingProperties()
using x3d::runtime::RenderingProperties; ///< Browser.getRenderingProperties()
using x3d::runtime::BrowserRequest; ///< a Script's loadURL or replaceWorld
using x3d::runtime::SaiContext;
using x3d::runtime::ScriptHandle; ///< 0 == kInvalidScriptHandle
using x3d::runtime::kInvalidScriptHandle;

} // namespace x3d::sdk

#endif // X3D_SDK_SESSION_HPP
