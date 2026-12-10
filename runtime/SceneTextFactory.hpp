#ifndef X3D_RUNTIME_SCENE_TEXT_FACTORY_HPP
#define X3D_RUNTIME_SCENE_TEXT_FACTORY_HPP

#include "ProfileFit.hpp"
#include "ResourceBudget.hpp"

#include <cstddef>
#include <functional>
#include <string>
#include <type_traits>
#include <utility>
#include "CoreTypes.hpp"

namespace x3d::runtime {

/// Parser behind the Browser scene-creation services. Context-aware parsers
/// receive the requesting Script's containing declarations for the call.
class SceneTextFactory {
public:
  SceneTextFactory() = default;
  SceneTextFactory(std::nullptr_t) {}

  using Roots = x3d::core::MFNode;
  using Simple = std::function<Roots(const std::string &, const Budget &)>;
  using Contextual = std::function<Roots(const std::string &, const Budget &, ModelCapabilities)>;

  // Keep a parser callable through the original two-argument API. When it is
  // installed in a Script, the same callable also accepts the containing scope.
  static Simple withContext(Contextual factory) { return BoundParser{std::move(factory)}; }

  // Existing host factories can still supply roots directly. They own the
  // policy for the content they create.
  template <class F>
    requires (!std::is_same_v<std::remove_cvref_t<F>, SceneTextFactory> &&
              (std::is_constructible_v<Contextual, F> || std::is_constructible_v<Simple, F>))
  SceneTextFactory(F &&factory) {
    if constexpr (std::is_constructible_v<Contextual, F>) {
      factory_ = std::forward<F>(factory);
    } else if (Simple simple(std::forward<F>(factory)); simple) {
      if (auto *parser = simple.target<BoundParser>()) {
        factory_ = std::move(parser->parse);
      } else {
        factory_ = [simple = std::move(simple)](const auto &text, const auto &budget, ModelCapabilities) {
          return simple(text, budget);
        };
      }
    }
  }

  explicit operator bool() const { return bool(factory_); }

  Roots operator()(const std::string &text, const Budget &budget,
                   ModelCapabilities containing = {}) const {
    return factory_(text, budget, containing);
  }

private:
  struct BoundParser {
    Contextual parse;
    Roots operator()(const std::string &text, const Budget &budget) const {
      return parse(text, budget, {});
    }
  };

  Contextual factory_;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_SCENE_TEXT_FACTORY_HPP
