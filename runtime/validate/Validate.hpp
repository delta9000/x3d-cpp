// Validate.hpp — document diagnostics, profile fit and version fit.
// One entry point for every consumer that reports problems in a parsed
// document: the `x3d validate` CLI, the import verifier, the C API and the
// X3DRC control protocol.
#ifndef X3D_RUNTIME_VALIDATE_HPP
#define X3D_RUNTIME_VALIDATE_HPP

#include "AssetResolver.hpp"
#include "DefName.hpp"
#include "ProfileFit.hpp"
#include "X3DDocument.hpp"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace x3d::runtime {

class RuntimeSession;

/// What a diagnostic is about. `categoryName` gives the stable token the CLI
/// and the wire protocols print.
enum class DiagnosticCategory : std::uint8_t {
  Range,          ///< "range": an out-of-range field value
  Proto,          ///< "proto": unresolved EXTERNPROTO, missing declaration, ...
  Inline,         ///< "inline": an Inline that did not load
  UnknownNode,    ///< "node": an unknown node element
  Value,          ///< "value": a malformed value or one that violates a field constraint
  CyclicUse,      ///< "use": a USE inside the node it names
  Version,        ///< "version": content newer than the declared version
  ProfileToken,   ///< "profile": a missing or unknown profile declaration
  ProfileExceeded,///< "profile": a component above the declared profile
  Route,          ///< "route": a ROUTE that does not resolve or bind
  DuplicateMeta,  ///< "dup-meta": the same <meta> pair twice
  UnusedProto,    ///< "unused-proto": a declaration with no instance
  IfsCoordIndex,  ///< "ifs-coord-index": IndexedFaceSet coordinates, no coordIndex
  IlsCoordIndex,  ///< "ils-coord-index": IndexedLineSet coordinates, no coordIndex
  HAnim,          ///< "hanim": an HAnimHumanoid finding
  DefName,        ///< "def": invalid DEF name or an authored name collision
  UnknownField,   ///< "field": a field name the node type does not have
  Syntax,         ///< "syntax": malformed syntax or invalid scene structure
  ProfileLimit,   ///< "limit": more than a browser of the declared profile must support
  Asset,          ///< "asset": a local file a url list names does not resolve
  Hint,           ///< "hint": valid content without effect (sceneHints only)
};

enum class DiagnosticSeverity : std::uint8_t { Warning, Error, Hint };

struct Diagnostic {
  DiagnosticCategory category;
  DiagnosticSeverity severity;
  std::string message;
  /// The typed source or resource diagnostic, if any.
  std::optional<extract::ResourceDiagnostic> resource;
  /// 1-based line in the validated file, 0 when unknown or in another file.
  /// `message` names it already.
  std::uint32_t line = 0;
};

std::string_view categoryName(DiagnosticCategory category);
std::string_view severityName(DiagnosticSeverity severity);

/// Checks beyond the reader's own diagnostics (range, proto, inline, reader,
/// duplicate meta, unused PROTO, coordIndex, LayerSet placement), which always run.
struct ValidateOptions {
  bool routes = true;   ///< ROUTE resolution and binding (on a copy of the scene)
  bool hanim = true;    ///< HAnimHumanoid structure and names
  bool profile = true;  ///< components above the declared profile and components
  bool defNames = true; ///< DEF names that are not XML Names
  bool fits = true;     ///< ValidationReport::profileFit and versionFit
  bool fileHeader = false; ///< require an authored file header and profile on parsed X3D inputs
  /// Optional asset bytes for profile file limits that depend on resolved URLs.
  /// Validation never opens files or fetches URLs on its own.
  extract::ResourceResolver resourceResolver{};
  /// Also ask `resourceResolver` for the texture, movie and Script url lists,
  /// and warn when a list of local candidates (relative paths or `file:`)
  /// resolves none of them. A list with any other scheme is not checked.
  bool assetFiles = false;
};

struct ValidationReport {
  std::vector<Diagnostic> diagnostics;
  /// The smallest profile whose components cover the scene; empty when a node
  /// is outside every profile table, or without ValidateOptions::fits.
  std::optional<Profile> profileFit;
  /// The lowest X3D version whose node and field set covers the scene; 3.0
  /// without ValidateOptions::fits.
  core::X3DVersion versionFit{3, 0};
  /// No diagnostic but ProfileLimit warnings: a file above what every browser of
  /// its profile must support is still valid (ISO/IEC 19775-1, 6.2.1 and 6.3.1).
  bool valid() const {
    return std::ranges::all_of(diagnostics, [](const Diagnostic &d) {
      return d.category == DiagnosticCategory::ProfileLimit;
    });
  }
};

/// Every diagnostic for `doc`, in a stable order: reader diagnostics, document
/// checks, routes, HAnim, profile exceedances, DEF names.
ValidationReport validate(const X3DDocument &doc, const ValidateOptions &options = {});

/// Valid content that has no effect: an empty first view, a sensor with nothing
/// to point at, an animation nothing starts, a Script input without a function.
/// Every entry has the category and severity Hint; none means the document is
/// wrong. Call after the first tick() of a session made from the document. A
/// check gives way to anything that could supply the missing part later, such as
/// a ROUTE into the field or a Script that reaches the node. Takes a snapshot of
/// its own; the session's own delta() goes on from where it was.
std::vector<Diagnostic> sceneHints(const RuntimeSession &session);

/// Check the X3D 4.0 simultaneous-light limit for the current presentation.
/// Call after tick() to include the current ROUTEs, selection and placements.
/// Uses the session's traversal budget and reports incomplete walks. Does not
/// advance the simulation, build meshes or change the extraction baseline.
std::vector<Diagnostic> validateActiveLighting(const RuntimeSession &session);

} // namespace x3d::runtime

#endif // X3D_RUNTIME_VALIDATE_HPP
