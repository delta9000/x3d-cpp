#ifndef X3D_RUNTIME_SCENE_TEXT_FACTORY_HPP
#define X3D_RUNTIME_SCENE_TEXT_FACTORY_HPP

#include "ProfileFit.hpp"
#include "ResourceBudget.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>
#include "CoreTypes.hpp"
#include "X3DProtoResolver.hpp"

namespace x3d::runtime {

class Scene;

/// One thing wrong with a text made into nodes at run time.
struct SceneTextProblem {
  std::uint32_t line = 0; ///< 1-based; 0 when unknown
  std::string message;    ///< names the line too, when it is known
  bool isRoute = false;   ///< a ROUTE that does not bind; else something the reader dropped
};

/// Parser behind the Browser scene-creation services. Context-aware parsers
/// receive the requesting Script's containing declarations for the call.
class SceneTextFactory {
public:
  SceneTextFactory() = default;
  SceneTextFactory(std::nullptr_t) {}

  using Roots = x3d::core::MFNode;
  /// The nodes of a text and its DEF names.
  struct Content {
    Roots roots;
    std::map<std::string, std::shared_ptr<x3d::nodes::X3DNode>> names;
    /// Content the parser recovered from that is not legal X3D (an unknown
    /// element or field, a value of the wrong form), one message each.
    std::vector<std::string> problems{};
    /// EXTERNPROTOs that could not be loaded, one message each. Their
    /// instances have no content; the text stays valid.
    std::vector<std::string> unresolved{};
    /// What the text holds beside its nodes: author fields, ROUTEs, PROTO
    /// declarations and interfaces. Null when the parser does not report it.
    std::shared_ptr<Scene> scene{};
  };
  /// What the text may refer to outside itself.
  struct References {
    /// Loads its EXTERNPROTOs; null loads none.
    x3d::codec::ProtoDeclarationResolver protos;
    /// The directory its relative urls resolve against.
    std::string baseUrl;
  };
  /// Valid text that holds no nodes. A Script gets a scene with no root nodes.
  struct NoNodes : std::runtime_error {
    using std::runtime_error::runtime_error;
  };
  using Simple = std::function<Roots(const std::string &, const Budget &)>;
  using Contextual = std::function<Roots(const std::string &, const Budget &, ModelCapabilities)>;
  using Named = std::function<Content(const std::string &, const Budget &, ModelCapabilities, const References &)>;

  // Keep a parser callable through the original two-argument API. When it is
  // installed in a Script, the same callable also accepts the containing scope.
  static Simple withNames(Named factory) { return BoundParser{std::move(factory)}; }

  // Existing host factories can still supply roots directly. They own the
  // policy for the content they create.
  template <class F>
    requires (!std::is_same_v<std::remove_cvref_t<F>, SceneTextFactory> &&
              (std::is_constructible_v<Contextual, F> || std::is_constructible_v<Simple, F>))
  SceneTextFactory(F &&factory) {
    if constexpr (std::is_constructible_v<Contextual, F>) {
      if (Contextual contextual(std::forward<F>(factory)); contextual)
        factory_ = unnamed(std::move(contextual));
    } else if (Simple simple(std::forward<F>(factory)); simple) {
      if (auto *parser = simple.target<BoundParser>()) {
        factory_ = std::move(parser->parse);
      } else {
        factory_ = [simple = std::move(simple)](const auto &text, const auto &budget, ModelCapabilities,
                                               const References &) {
          return Content{simple(text, budget), {}};
        };
      }
    }
  }

  explicit operator bool() const { return bool(factory_); }

  Roots operator()(const std::string &text, const Budget &budget,
                   ModelCapabilities containing = {}) const {
    return content(text, budget, containing).roots;
  }
  Content content(const std::string &text, const Budget &budget,
                  ModelCapabilities containing = {}, const References &references = {}) const {
    return factory_(text, budget, containing, references);
  }

private:
  static Named unnamed(Contextual factory) {
    return [factory = std::move(factory)](const std::string &text, const Budget &budget,
                                          ModelCapabilities containing, const References &) {
      return Content{factory(text, budget, containing), {}};
    };
  }

  struct BoundParser {
    Named parse;
    Roots operator()(const std::string &text, const Budget &budget) const {
      return parse(text, budget, {}, {}).roots;
    }
  };

  Named factory_;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_SCENE_TEXT_FACTORY_HPP
