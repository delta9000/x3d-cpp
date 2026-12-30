// InlineResolver.hpp — the Inline loader callback type, split from InlineExpand.hpp
// so the parse and bridge APIs can name it without the expansion engine.
#ifndef X3D_RUNTIME_INLINE_RESOLVER_HPP
#define X3D_RUNTIME_INLINE_RESOLVER_HPP

#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace x3d::runtime {

class Scene;

/// Resolve an Inline's url list to a parsed sub-scene (null on failure).
/// Declared X3D 4.x worlds pass one candidate at a time so the SDK can
/// check capabilities before accepting it. A loader may throw InlineCycleError
/// to preserve a cycle rejection reason.
using InlineResolver = std::function<std::shared_ptr<Scene>(
    const std::vector<std::string> &urls, const std::string &baseUrl)>;

// Optional failure detail from an Inline loader. Other exceptions keep their
// existing behavior; only this cycle signal becomes a lenient Inline warning.
class InlineCycleError : public std::runtime_error {
public:
  using std::runtime_error::runtime_error;
  InlineCycleError(const std::string &what, std::string url)
      : std::runtime_error(what), url_(std::move(url)) {}
  /// The rejected (already loading) document URL; empty when not supplied.
  const std::string &url() const { return url_; }

private:
  std::string url_;
};

// A loader whose bytes are still on their way (an AssetResolver answered
// Pending). The Inline stays unexpanded and is listed in Scene::pendingInlines;
// a session asks again on a later tick. Not a failure: no warning is recorded.
class InlinePendingError : public std::runtime_error {
public:
  explicit InlinePendingError(std::string url)
      : std::runtime_error("Inline content pending: " + url), url_(std::move(url)) {}
  /// The candidate whose bytes are pending.
  const std::string &url() const { return url_; }

private:
  std::string url_;
};

/// The first candidate a document loader fetched and could not read.
struct UnreadableDocument {
  std::string url;    ///< As authored.
  std::string reason; ///< The parser's message.
};

/**
 * @brief Tells why a loader that returned null failed.
 * @details A loader skips a candidate that does not parse, as it skips a missing
 *          one, and returns null when none is left. The caller opens a scope
 *          around the load; the loader records the document in the innermost
 *          scope of its thread, which keeps the first. note() without a scope
 *          does nothing, and nothing is recorded for a loader that does not
 *          call it.
 */
class LoadFailureScope {
public:
  LoadFailureScope();
  ~LoadFailureScope();
  LoadFailureScope(const LoadFailureScope &) = delete;
  LoadFailureScope &operator=(const LoadFailureScope &) = delete;

  static void note(const std::string &url, const std::string &reason);
  const std::optional<UnreadableDocument> &first() const { return first_; }

private:
  LoadFailureScope *outer_;
  std::optional<UnreadableDocument> first_;
};

} // namespace x3d::runtime

#endif
