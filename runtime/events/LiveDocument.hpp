// LiveDocument.hpp — a running scene, or one node of it, as a document that a
// writer can save.
#ifndef X3D_RUNTIME_LIVE_DOCUMENT_HPP
#define X3D_RUNTIME_LIVE_DOCUMENT_HPP

#include "AuthoredScene.hpp"
#include "X3DDocument.hpp"

#include <cstddef>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::runtime {

/**
 * @brief The document that would build the scene as it is now.
 * @details It shares the scene's nodes: field values, ROUTEs, node lists and
 *          PROTO interface values are the current ones. An Inline and an
 *          InlineGeometry keep their url, and a PROTO instance stays an
 *          instance of its declaration.
 *
 *          DEF names of created text are local to that text, so two nodes can
 *          have the same one. While this object lives, such nodes and
 *          declarations carry a name of their own (`Lamp_2`), and so does a
 *          nameless node that a ROUTE or a second place needs. The destructor
 *          puts every name back. Write the document and let go of it before
 *          the scene runs on.
 */
class LiveDocument {
public:
  /// The whole scene, or with `at` that node with what is below it, the ROUTEs
  /// between those nodes and the declarations they use. Throws
  /// std::length_error once the text is sure to be longer than `maxBytes`.
  LiveDocument(X3DExecutionContext &ctx, const X3DDocument &source, const std::shared_ptr<X3DNode> &at = nullptr,
               std::size_t maxBytes = static_cast<std::size_t>(-1));
  ~LiveDocument();
  LiveDocument(const LiveDocument &) = delete;
  LiveDocument &operator=(const LiveDocument &) = delete;

  const X3DDocument &document() const { return out_; }
  /// What the document leaves out, one sentence each.
  const std::vector<std::string> &omitted() const { return omitted_; }

private:
  void collect(std::shared_ptr<X3DNode> node, std::size_t depth);
  void collectInstance(ProtoInstance &instance, std::size_t depth);
  void count(const X3DNode &node);
  void nameNodes();
  std::string freeName(const std::string &wanted);
  void rename(const std::shared_ptr<X3DNode> &node, const std::string &name);
  /// The name the text can call a node by, or empty.
  std::string nameOf(const std::shared_ptr<X3DNode> &node);
  std::string importName(const std::shared_ptr<X3DNode> &node);
  void addStatements();
  void addRoutes();
  void addWaitingRoutes();
  void addDeclarations();
  std::string declare(const std::shared_ptr<ProtoDeclaration> &local,
                      const std::shared_ptr<ExternProtoDeclaration> &external);
  void raiseVersion();
  void retitle(std::string &text, const std::string &now);

  X3DExecutionContext &ctx_;
  const X3DDocument &source_;
  const Scene &scope_; // the scene that `at` is in
  const std::shared_ptr<X3DNode> at_;
  AuthoredScene authored_;
  std::size_t room_;
  X3DDocument out_;
  std::vector<std::string> omitted_;

  std::vector<std::shared_ptr<X3DNode>> nodes_; // in the order they are written
  std::unordered_set<const X3DNode *> written_, repeated_;
  std::vector<ProtoInstance *> instances_; // whose name must be that of a declaration
  std::unordered_set<std::string> names_, protoNames_;
  std::unordered_map<const X3DNode *, std::string> nameOf_;
  std::unordered_map<const void *, std::string> declared_;
  std::unordered_map<std::string, std::vector<std::pair<std::string, std::string>>> declaredText_; // wanted name: text, name
  std::vector<std::pair<std::shared_ptr<X3DNode>, std::string>> oldNames_;
  std::vector<std::pair<std::string *, std::string>> oldTitles_;
  bool units_ = false;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_LIVE_DOCUMENT_HPP
