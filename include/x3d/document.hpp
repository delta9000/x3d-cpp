// Load, validate and serialize documents with x3d_cpp::sdk.
#ifndef X3D_SDK_DOCUMENT_HPP
#define X3D_SDK_DOCUMENT_HPP

#include "CanonicalXmlWriter.hpp"
#include "JsonWriter.hpp"
#include "Validate.hpp"
#include "Vrml97Writer.hpp"
#include "VrmlWriter.hpp"
#include "X3DDocument.hpp"
#include "X3DParse.hpp"
#include "XmlWriter.hpp"

namespace x3d::sdk {

// Loading
using x3d::codec::parseFile;
using x3d::codec::parseDocument;
using x3d::codec::LoadResult;      ///< non-throwing load outcome
using x3d::codec::loadFile;        ///< parseFile without exceptions
using x3d::codec::loadDocument;    ///< parseDocument without exceptions
using x3d::codec::loadStatusName;
using x3d::codec::FileReadError;
using x3d::codec::ParseLimits;     ///< input, depth, node, PROTO, Inline and field budgets
using x3d::ParseResourceLimitError; ///< a ParseLimits limit was exceeded
using x3d::Budget;                  ///< caller-owned deadline and cancel flag (ADR-0099)
using x3d::OperationCancelled;      ///< a Budget stopped the operation
using x3d::codec::Encoding;
using x3d::codec::localFileProtoResolver; ///< default file-local EXTERNPROTO resolver (cycle-safe)
using x3d::codec::ProtoDeclarationResolver;

using x3d::runtime::X3DDocument;
using x3d::runtime::Scene;
using x3d::runtime::Profile;
using x3d::runtime::Head;
using x3d::runtime::Component;
using x3d::runtime::Unit;
using x3d::runtime::Meta;
using x3d::runtime::Route; ///< endpoints use DEF-name strings
using x3d::nodes::X3DNode;
using x3d::core::RangeDiagnostic; ///< out-of-range value retained by lenient reads
using x3d::runtime::ProtoWarning;

// Validation and profile fit
using x3d::runtime::validate;          ///< every diagnostic, profile fit, version fit
using x3d::runtime::validateActiveLighting;
using x3d::runtime::ValidateOptions;
using x3d::runtime::ValidationReport;
using x3d::runtime::Diagnostic;
using x3d::runtime::DiagnosticCategory;
using x3d::runtime::DiagnosticSeverity;
using x3d::runtime::categoryName;      ///< stable token, e.g. "route"
using x3d::runtime::severityName;
using x3d::runtime::isValidDefName;
using x3d::runtime::ComponentShortfall;
using x3d::runtime::HostCapabilities;
using x3d::runtime::ComponentPrerequisiteShortfall;
using x3d::runtime::hostPrerequisiteShortfalls;
using x3d::runtime::fittingProfile;    ///< smallest profile covering a Scene
using x3d::runtime::profileShortfalls; ///< components above a profile

// Serialization — reflection-driven writers (writeDocument(doc) -> std::string).
using x3d::codec::WriterOptions;
using x3d::codec::XmlWriter;
using x3d::codec::JsonWriter;
using x3d::codec::VrmlWriter;
using x3d::codec::Vrml97Writer;
using x3d::codec::Vrml97WriteWarning;
using x3d::codec::CanonicalXmlWriter;

} // namespace x3d::sdk

#endif // X3D_SDK_DOCUMENT_HPP
