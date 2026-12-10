#ifndef X3D_RUNTIME_VALIDATE_INTERNAL_HPP
#define X3D_RUNTIME_VALIDATE_INTERNAL_HPP

#include "Validate.hpp"
#include "x3d/nodes/X3DNode.hpp"

#include <any>
#include <utility>

namespace x3d::nodes { class IndexedFaceSet; }

namespace x3d::runtime::validation_detail {

using nodes::X3DNode;
using Category = DiagnosticCategory;
using Severity = DiagnosticSeverity;

using Diagnostics = std::vector<Diagnostic>;

inline void add(Diagnostics &out, Category category, Severity severity, std::string message,
         const extract::ResourceDiagnostic *resource = nullptr) {
  Diagnostic d{category, severity, std::move(message), std::nullopt};
  if (resource && resource->present()) d.resource = *resource;
  out.push_back(std::move(d));
}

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
  for (const auto &field : node.fields()) visitNodeField(node, field, visit);
}

void indexedGeometry(const X3DDocument &doc, Diagnostics &out);
void indexedFaceSetValues(const nodes::IndexedFaceSet &mesh, Diagnostics &out);
void restrictedIndexedFaces(const nodes::IndexedFaceSet &mesh, Diagnostics &out);

bool listedAnnexNode(Profile profile, std::string_view type);
void profileFieldLimits(const X3DNode &node, Profile profile, Diagnostics &out);
void checkProfileInitialValues(const Scene &scene, const core::SFNode &node, Profile profile,
                               const extract::ResourceResolver &resolver, Diagnostics &out);
void profileExceedances(const X3DDocument &doc, const extract::ResourceResolver &resolver,
                        std::optional<Profile> apiProfile, Diagnostics &out);

void sceneStructure(const Scene &rootScene, const ValidateOptions &options,
                    std::optional<Profile> apiProfile, Diagnostics &out);

} // namespace x3d::runtime::validation_detail

#endif
