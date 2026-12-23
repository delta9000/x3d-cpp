// ProtoDeclarations.hpp — the PROTO and EXTERNPROTO declarations a Script can
// read and make instances of (ISO/IEC 19775-2 6.4.9 to 6.4.14, 6.9). Shared by
// the ECMAScript Browser services and the X3DRC Java Script host.
#ifndef X3D_RUNTIME_PROTO_DECLARATIONS_HPP
#define X3D_RUNTIME_PROTO_DECLARATIONS_HPP

#include "CoreTypes.hpp"
#include "ResourceBudget.hpp"
#include "X3DProto.hpp"

#include <memory>
#include <string>
#include <vector>

namespace x3d::runtime {
class Scene;
class X3DDocument;
} // namespace x3d::runtime

namespace x3d::runtime::proto_declarations {

/// One declaration: `external` for an EXTERNPROTO, else `proto`.
struct Declaration {
  std::shared_ptr<ProtoDeclaration> proto;
  std::shared_ptr<ExternProtoDeclaration> external;

  const std::string &name() const { return external ? external->name : proto->name; }
  const std::vector<ProtoField> &fields() const { return external ? external->interface : proto->interface; }
  friend bool operator==(const Declaration &, const Declaration &) = default;
};

/// The PROTO or EXTERNPROTO declarations of `scene`, in document order.
std::vector<Declaration> of(const Scene &scene, bool external);
/// Replace them.
void set(Scene &scene, bool external, const std::vector<Declaration> &declarations);
/// Give `name` the declaration, replacing the one that has it. The declaration
/// is copied when its own name is another.
void update(Scene &scene, const std::string &name, Declaration declaration);
/// False when `scene` has no such declaration.
bool remove(Scene &scene, bool external, const std::string &name);

enum class LoadState { NotStarted, InProgress, Complete, Failed };

/// What loading the document did about an EXTERNPROTO: nothing before the
/// first instance names it.
LoadState loadState(const Scene &scene, const X3DDocument *document, const ExternProtoDeclaration &declaration);

/// A new instance with the interface's default values, in a scene of its own
/// (adoptFragment). `node` is null while `state` is not Complete.
struct Instance {
  LoadState state = LoadState::Failed;
  std::shared_ptr<X3DNode> node;
  std::shared_ptr<Scene> scene;
  std::string problem;
};
/// The resolver fetches an EXTERNPROTO, relative to `baseUrl` when the
/// declaration does not know its document. Expansion is charged to a parse
/// meter of its own and stops at `budget`.
Instance instantiate(const Scene &scene, const Declaration &declaration,
                     const ProtoDeclarationResolver &resolver, const std::string &baseUrl, const Budget &budget);

} // namespace x3d::runtime::proto_declarations

#endif // X3D_RUNTIME_PROTO_DECLARATIONS_HPP
