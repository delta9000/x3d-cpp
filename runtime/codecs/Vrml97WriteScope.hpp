#ifndef X3D_VRML97_WRITE_SCOPE_HPP
#define X3D_VRML97_WRITE_SCOPE_HPP

#include "Vrml97Writer.hpp"
#include "X3DProto.hpp"

#include <iosfwd>
#include <string_view>
#include <unordered_set>

namespace x3d::codec::vrml97 {

void requireIdentifier(std::string_view name);
bool supportsNode(std::string_view type);
std::string_view nodeType(std::string_view x3dType);
struct ConvertedField {
  const char *name;
  core::X3DFieldType type;
  std::any value;
};
bool hasConvertedField(std::string_view type);
ConvertedField convertField(const nodes::X3DNode &node, std::string_view type);
bool supportsDeclaration(core::X3DFieldType type);
const char *accessName(core::AccessType access);
std::optional<core::AccessType> fieldAccess(std::string_view type,
                                            std::string_view field);
struct Member {
  std::string name;
  core::X3DFieldType type;
  core::AccessType access;
};

std::optional<Member> builtinMember(const nodes::X3DNode &node, std::string_view name);
std::optional<Member> protoMember(const std::vector<runtime::ProtoField> &fields,
                                  std::string_view name);

struct Diagnostics {
  std::vector<Vrml97WriteWarning> &warnings;
  // A prior subtree visit may precede a failed conversion of a shared node.
  std::unordered_map<const nodes::X3DNode *, bool> visitedDrops; // true once warned
  bool warnedMetadata = false;

  void metadata();
  void node(std::string_view type, const std::string &def);
  void field(std::string_view type, const std::string &def,
             const std::string &fieldName);
  void statement(std::string description);
  void droppedTree(const nodes::X3DNode &node, bool unsupported = false);
};

struct WriteScope {
  explicit WriteScope(Diagnostics &diagnostics, const WriteScope *parent = nullptr)
      : diagnostics(diagnostics), parent(parent) {}

  using Interface = std::vector<runtime::ProtoField>;
  struct Endpoint {
    std::shared_ptr<const nodes::X3DNode> node;
    const Interface *interface = nullptr;
    std::vector<core::FieldInfo> scriptFields;
  };

  Diagnostics &diagnostics;
  const WriteScope *parent;
  const Interface *interface = nullptr; // containing PROTO's interface
  std::unordered_set<const nodes::X3DNode *> openNodes;
  std::unordered_map<std::string, Endpoint> defs;
  // Null marks a local declaration that was omitted and still shadows a name.
  std::unordered_map<std::string, const Interface *> prototypes;

  const Interface *findPrototype(const std::string &name) const;
  const runtime::ProtoField *isTarget(const std::optional<Member> &member,
                                    std::string_view name) const;
  void writeRoute(std::ostringstream &os, const runtime::Route &route,
                  std::string_view indent) const;
};

} // namespace x3d::codec::vrml97

#endif
