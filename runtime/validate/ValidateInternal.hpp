#ifndef X3D_RUNTIME_VALIDATE_INTERNAL_HPP
#define X3D_RUNTIME_VALIDATE_INTERNAL_HPP

#include "FieldRead.hpp"
#include "NodeTypeChecks.hpp"
#include "Validate.hpp"
#include "x3d/nodes/X3DNode.hpp"

#include <any>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>

namespace x3d::nodes {
class IndexedFaceSet;
class X3DGeometricPropertyNode;
class X3DGeometryNode;
class X3DInterpolatorNode;
class X3DMetadataObject;
}

namespace x3d::runtime::validation_detail {

using nodes::X3DNode;
using Category = DiagnosticCategory;
using Severity = DiagnosticSeverity;

using Diagnostics = std::vector<Diagnostic>;

/// `line` is one that `message` names already; addAt() adds it to the text.
inline void add(Diagnostics &out, Category category, Severity severity, std::string message,
         const extract::ResourceDiagnostic *resource = nullptr, std::uint32_t line = 0) {
  Diagnostic d{category, severity, std::move(message), std::nullopt, line};
  if (resource && resource->present()) d.resource = *resource;
  out.push_back(std::move(d));
}

/// Content above what a browser of the declared profile must support, which
/// leaves the document valid.
inline void addLimit(Diagnostics &out, std::string message) {
  add(out, Category::ProfileLimit, Severity::Warning, std::move(message));
}

/// " (line N)", or nothing for an unknown line.
inline std::string lineSuffix(std::uint32_t line) {
  return line == 0 ? std::string() : " (line " + std::to_string(line) + ")";
}

/// add() for a problem on a known line, which ends the message.
inline void addAt(Diagnostics &out, std::uint32_t line, Category category, Severity severity,
                  std::string message, const extract::ResourceDiagnostic *resource = nullptr) {
  add(out, category, severity, std::move(message) + lineSuffix(line), resource, line);
}

/// What a node without a DEF stands in: the nearest node above it that has one,
/// or the PROTO whose body holds it. Reads the graph at the first question, and
/// must not outlive it.
class Surroundings {
public:
  explicit Surroundings(const Scene &scene) : scene_(&scene) {}
  explicit Surroundings(const ProtoDeclaration &declaration) : declaration_(&declaration) {}

  /// "in DEF 'Vase'", "in PROTO 'Lamp'", or nothing.
  std::string of(const X3DNode &node);

private:
  void read(const std::shared_ptr<X3DNode> &root, const X3DNode *above);
  const Scene *scene_ = nullptr;
  const ProtoDeclaration *declaration_ = nullptr;
  bool read_ = false;
  std::unordered_map<const X3DNode *, const X3DNode *> above_;
  /// Nodes given to a node field of an instance -> its first node. They stand
  /// in the graph below the body and are not part of it.
  std::unordered_multimap<const X3DNode *, const X3DNode *> given_;
};

/// End the diagnostics added since index `first` with the DEF and line of the
/// node they are about, or with what the node stands in when it has no DEF. A
/// message that names a DEF or line already is left with it.
void locate(Diagnostics &out, std::size_t first, const X3DNode &node, Surroundings *around = nullptr);

template <class Visit>
void visitNodeField(const X3DNode &node, const core::FieldInfo &field, Visit &&visit) {
  if (!field.isNode() || !field.isReadable() || !field.get) return;
  const auto value = field.get(node);
  if (field.type == core::X3DFieldType::SFNode) {
    if (const auto *child = std::any_cast<core::SFNode>(&value); child && *child) visit(*child);
  } else if (const auto *children = std::any_cast<core::MFNode>(&value)) {
    for (const auto &child : *children)
      if (child) visit(child);
  }
}

template <class Visit> void forEachChild(const X3DNode &node, Visit &&visit) {
  forEachChildNode(node, [&](const auto &, const auto &child) { visit(child); });
}

void indexedGeometry(const X3DDocument &doc, Diagnostics &out);
void indexedFaceSetValues(const nodes::IndexedFaceSet &mesh, Diagnostics &out);
void restrictedIndexedFaces(const nodes::IndexedFaceSet &mesh, Diagnostics &out);

bool listedAnnexNode(Profile profile, std::string_view type);
using ProfileFieldChecks = NodeTypeChecks<nodes::X3DMetadataObject, nodes::X3DGeometryNode,
                                         nodes::X3DGeometricPropertyNode, nodes::X3DInterpolatorNode>;
void profileFieldLimits(ProfileFieldChecks::Match match, Profile profile, Diagnostics &out);
void checkProfileInitialValues(const Scene &scene, const core::SFNode &node, Profile profile,
                               const extract::ResourceResolver &resolver, Diagnostics &out);
void profileExceedances(const X3DDocument &doc, const extract::ResourceResolver &resolver,
                        std::optional<Profile> apiProfile, Diagnostics &out);

void sceneStructure(const Scene &rootScene, const ValidateOptions &options,
                    std::optional<Profile> apiProfile, Diagnostics &out);

} // namespace x3d::runtime::validation_detail

#endif
