// Slim authoring surface: construct an X3D scene graph, range-validate it, and
// serialize it. Deliberately excludes parse, execution context, extraction,
// physics, script, sound, and IO seams. Link x3d_cpp::authoring.
//
//   x3d::authoring::SceneBuilder builds the scene, collectRangeWarnings checks
//   it and XmlWriter, JsonWriter or VrmlWriter gives the text.
//
// Reference: docs/wiki/reference/subsystems/authoring.md. Example:
// examples/embed_minimal/authoring.cpp.
#ifndef X3D_AUTHORING_HPP
#define X3D_AUTHORING_HPP

#include "X3DDocument.hpp"
#include "X3DRangeValidate.hpp"
#include "SceneBuilder.hpp"
#include "ProfileFit.hpp"
#include "codecs/X3DCodecs.hpp"
// There is no single all-nodes umbrella header; X3DNodeFactory.hpp maps type
// names to instances but does not expose concrete node classes. Include the
// factory plus the concrete node headers authoring consumers construct
// directly. Node headers are reachable bare-name via the x3d_cpp include dirs.
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/Box.hpp"

namespace x3d::authoring {
using x3d::runtime::X3DDocument;
using x3d::runtime::Scene;
using x3d::runtime::Head;
using x3d::runtime::Component;
using x3d::runtime::Unit;
using x3d::runtime::Meta;
using x3d::runtime::Route;
using x3d::runtime::Profile;
using x3d::runtime::ComponentShortfall;
using x3d::runtime::fittingProfile;    ///< smallest profile covering a Scene
using x3d::runtime::profileShortfalls; ///< components above a profile
using x3d::runtime::isValidDefName;    ///< the DEF-name grammar
using x3d::runtime::NameAllocator;     ///< valid, unique DEF names from any text
using x3d::runtime::collectRangeWarnings; ///< out-of-range values in a node graph
using x3d::codec::WriterOptions;
using x3d::codec::XmlWriter;
using x3d::codec::JsonWriter;
using x3d::codec::VrmlWriter;
using x3d::codec::Vrml97Writer;
using x3d::codec::Vrml97WriteWarning;
using x3d::codec::CanonicalXmlWriter;
// SceneBuilder and Node<T> (SceneBuilder.hpp) are declared in this namespace.
} // namespace x3d::authoring

#endif // X3D_AUTHORING_HPP
