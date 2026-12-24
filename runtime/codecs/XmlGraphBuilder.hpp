// Shared scene-graph construction for the ordinary and canonical XML renderers.
#ifndef X3D_XML_GRAPH_BUILDER_HPP
#define X3D_XML_GRAPH_BUILDER_HPP

#include "LiveInstances.hpp"
#include "WriteNodeGuard.hpp"
#include "WriterOptions.hpp"

#include <any>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::nodes {
class X3DNode;
}
namespace x3d::core {
enum class X3DFieldType;
struct FieldInfo;
} // namespace x3d::core
namespace x3d::runtime {
class DynamicFieldStore;
struct ExternProtoDeclaration;
struct IsConnection;
struct ProtoBody;
struct ProtoDeclaration;
struct ProtoField;
struct Unit;
class ProtoInstance;
class Scene;
class AuthoredScalarFields;
} // namespace x3d::runtime
namespace x3d::xml {
struct Element;
}

namespace x3d::codec {

struct XmlGraphPolicy {
  // Formats factory defaults and retained values before optional rounding.
  std::string (*formatValue)(core::X3DFieldType, const std::any &);
  bool authoredChildOrder;
  bool sortAttributes;
  WriterOptions options = {};
  // Declared document version; enum tokens are written in its spelling.
  // Empty (a bare scene or node) writes the current spelling.
  std::string version = {};
};

class XmlGraphBuilder {
public:
  explicit XmlGraphBuilder(
      XmlGraphPolicy policy,
      const runtime::DynamicFieldStore *authorFields = nullptr,
      LiveInstances instances = {})
      : policy_(std::move(policy)), authorFields_(authorFields),
        instances_(std::move(instances)) {}

  void writeSceneInto(xml::Element *element, const runtime::Scene &scene,
                      const std::vector<runtime::Unit> *units = nullptr);
  std::unique_ptr<xml::Element>
  writeNodeElement(const std::shared_ptr<nodes::X3DNode> &node,
                   const std::string &containerOverride);
  void orderAttributes(xml::Element &element) const;

private:
  XmlGraphPolicy policy_;
  std::unordered_set<const nodes::X3DNode *> seen_;
  WriteNodeState writeState_; // cycle and depth guard, see WriteNodeGuard.hpp
  std::unordered_map<std::string, std::shared_ptr<nodes::X3DNode>> defaults_;
  const runtime::Scene *scene_ = nullptr;
  // Parked unknown-type children: the document's Scene::opaqueChildren, or a
  // PROTO body's ProtoDeclaration::opaqueChildren.
  const std::unordered_map<const nodes::X3DNode *, std::vector<std::shared_ptr<nodes::X3DNode>>>
      *opaque_ = nullptr;
  const runtime::AuthoredScalarFields *unitDefaults_ = nullptr;
  // Document units: dimensional values are written back in them (REQ-UNIT).
  const std::vector<runtime::Unit> *units_ = nullptr;
  const runtime::DynamicFieldStore *authorFields_ = nullptr;
  LiveInstances instances_;
  const std::vector<runtime::IsConnection> *bodyIsc_ = nullptr;
  const runtime::ProtoBody *bodyOrder_ = nullptr;

  std::string formatEmittedValue(core::X3DFieldType type,
                                 const std::any &value) const;
  nodes::X3DNode *defaultFor(const std::string &typeName);
  void writeAuthorFields(xml::Element &element, const nodes::X3DNode &node);
  void writeNodeField(xml::Element &parent,
                      const std::shared_ptr<nodes::X3DNode> &owner,
                      const core::FieldInfo &field);
  std::unique_ptr<xml::Element>
  writeProtoInstanceElement(const runtime::ProtoInstance &source,
                            const std::string &containerOverride);
  std::unique_ptr<xml::Element>
  writeProtoFieldElement(const runtime::ProtoField &f,
                         const runtime::ProtoDeclaration *owner = nullptr);
  std::unique_ptr<xml::Element>
  writeProtoDeclareElement(const runtime::ProtoDeclaration &declaration);
  std::unique_ptr<xml::Element> writeExternProtoDeclareElement(
      const runtime::ExternProtoDeclaration &declaration);
  static void
  attachIsBlocks(xml::Element &element,
                 const std::shared_ptr<nodes::X3DNode> &node,
                 const std::vector<runtime::IsConnection> &connections);
};

} // namespace x3d::codec
#endif // X3D_XML_GRAPH_BUILDER_HPP
