// ForwardUses.hpp — a USE written before its DEF.
//
// The X3D 4.1 draft (4.4.3) lets a USE come before the DEF it names, in the
// same file or prototype body. What the shared node is (its type, and so the
// field it goes in) is known only at the DEF. So a reader that meets such a
// USE reads the text twice: the first reading notes every DEF and USE, and the
// second one makes the node at its USE and fills that same node in at its DEF.
// Every other document is read once.
#ifndef X3D_PARSE_FORWARD_USES_HPP
#define X3D_PARSE_FORWARD_USES_HPP

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace x3d::nodes {
class X3DNode;
} // namespace x3d::nodes

namespace x3d::runtime {
class ProtoInstanceTemplate;
class Scene;
struct ProtoInstance;
struct ReaderWarning;
struct X3DDocument;
} // namespace x3d::runtime

namespace x3d::codec::build {

/// A DEF or USE is known by the source offset of its statement.
class ForwardUses {
  static constexpr std::size_t kNone = static_cast<std::size_t>(-1);

public:
  /// Read a document with `read`, a second time when a USE needs it.
  template <class Read> auto readDocument(Read &&read) {
    begin();
    const auto before = workSoFar();
    {
      auto document = read();
      if (!plan()) return document;
    }
    rewind(before);
    return read();
  }

  /// Call once the version of the document is known.
  void setDocument(const runtime::X3DDocument &document);
  /// True when names may be used before they are declared (X3D 4.1 and later).
  bool anyOrder() const { return anyOrder_; }

  /// The node that a USE names, or null, with a warning. `nodeType` is the type
  /// written with the USE, empty in the VRML encodings.
  std::shared_ptr<nodes::X3DNode> resolve(const runtime::Scene &scene, const std::string &name,
                                          std::size_t offset, std::string_view nodeType,
                                          std::vector<runtime::ReaderWarning> &warnings);

  /// The node an earlier USE made for the DEF at `offset`, still empty; null
  /// when none did. `unknown` asks for a node of an unknown type.
  std::shared_ptr<nodes::X3DNode> take(std::size_t offset, bool unknown = false);

  /// Note that the DEF at `offset` now names `node`.
  void define(const std::string &name, std::size_t offset, const nodes::X3DNode &node);
  /// The node that stands for a prototype instance, whose Body has closed.
  std::shared_ptr<runtime::ProtoInstanceTemplate> makeInstance(runtime::ProtoInstance instance,
                                                               std::size_t offset);

  /// The USEs read while it lives are inside one node. Every node has one; `name`
  /// is its DEF, or empty.
  class Body {
  public:
    Body(ForwardUses &owner, const std::string &name, std::size_t offset);
    /// Inside no node: the value of an author field, which its node does not contain.
    explicit Body(ForwardUses &owner)
        : owner_(owner), outer_(std::exchange(owner.inside_, kNone)), depth_(owner.depth_) {}
    ~Body() {
      owner_.inside_ = outer_;
      owner_.depth_ = depth_;
    }
    Body(const Body &) = delete;
    Body &operator=(const Body &) = delete;

  private:
    ForwardUses &owner_;
    std::size_t outer_, depth_;
  };

  /// A prototype declaration, which has names of its own.
  class NameScope {
  public:
    explicit NameScope(ForwardUses &owner)
        : body_(owner), owner_(owner), outer_(std::exchange(owner.scope_, ++owner.scopes_)) {}
    ~NameScope() { owner_.scope_ = outer_; }
    NameScope(const NameScope &) = delete;
    NameScope &operator=(const NameScope &) = delete;

  private:
    Body body_;
    ForwardUses &owner_;
    std::size_t outer_;
  };

private:
  enum class Kind { Node, Unknown, Instance };
  struct Declaration {
    std::string name;
    std::size_t scope, offset;
    std::size_t inside;            // the innermost declaration around it
    std::size_t depth;             // nodes around it
    std::size_t deepest;           // the same of what it holds
    std::size_t definedAt = kNone; // USEs read before the name was defined
    Kind kind = Kind::Node;
    std::string type, containerField;
  };
  struct Use {
    std::string name;
    std::size_t scope, offset;
    std::size_t inside, depth;
    bool resolved;
  };
  struct Work {
    std::size_t nodes, valueDiagnostics;
  };

  static Work workSoFar();
  static void rewind(const Work &work);
  void begin();
  bool plan();
  using Edges = std::vector<std::vector<std::pair<std::size_t, std::size_t>>>;
  void checkDepth(const Edges &below) const;
  std::size_t declare(const std::string &name, std::size_t offset);
  std::shared_ptr<nodes::X3DNode> makeEmpty(const Declaration &declaration) const;

  bool anyOrder_ = false;
  bool noting_ = false; // the first reading, in a document where order is free
  bool unresolved_ = false;
  std::size_t inside_ = kNone, depth_ = 0, scope_ = 0, scopes_ = 0;
  std::vector<Declaration> declarations_;
  std::vector<Use> uses_;
  std::unordered_map<std::size_t, std::size_t> instances_; // by offset

  // The second reading.
  std::unordered_map<std::size_t, std::size_t> planned_; // USE offset to declaration, kNone for a cycle
  std::unordered_map<std::size_t, std::shared_ptr<nodes::X3DNode>> made_; // by DEF offset
};

} // namespace x3d::codec::build

#endif
