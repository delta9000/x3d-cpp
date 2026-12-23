// DEF-name grammar and a generator of valid, unique DEF names. Shared by the
// validator, SceneBuilder and the mesh importer so they agree on one grammar.
#ifndef X3D_RUNTIME_DEF_NAME_HPP
#define X3D_RUNTIME_DEF_NAME_HPP

#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

namespace x3d::runtime {

/// Whether `name` is usable as a DEF name: an XML Name (a letter, '_', ':' or
/// a non-ASCII byte, then those or digits, '.' and '-').
inline bool isValidDefName(std::string_view name) {
  if (name.empty()) return false;
  auto start = [](unsigned char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' || c == ':' || c >= 0x80;
  };
  if (!start(static_cast<unsigned char>(name.front()))) return false;
  for (unsigned char c : name.substr(1))
    if (!start(c) && !(c >= '0' && c <= '9') && c != '.' && c != '-') return false;
  return true;
}

/// Makes valid, unique DEF names from arbitrary source names (asset node
/// names, user input). Characters outside the grammar become '_', a name that
/// cannot start a DEF gains a leading '_', and repeats get "_2", "_3", ...
class NameAllocator {
public:
  /// A valid DEF name based on `wanted`, or on `fallback` when `wanted` has
  /// no usable characters. Never returns a name it returned before.
  std::string make(const std::string &wanted, const std::string &fallback) {
    std::string s;
    for (char c : wanted) {
      const auto u = static_cast<unsigned char>(c);
      const bool alnum = (u >= 'A' && u <= 'Z') || (u >= 'a' && u <= 'z') || (u >= '0' && u <= '9');
      s += (alnum || c == '_' || c == '-' || u >= 0x80) ? c : '_';
    }
    if (s.empty()) s = fallback;
    if (!isValidDefName(s)) s = "_" + s;
    std::string out = s;
    if (used_.count(out)) {
      // Names are never released, so resume where the last repeat of `s` ended.
      int &n = next_.try_emplace(s, 2).first->second;
      do out = s + "_" + std::to_string(n++);
      while (used_.count(out));
    }
    used_.insert(out);
    return out;
  }

  /// Mark `name` as taken, so make() never returns it.
  void reserve(const std::string &name) { used_.insert(name); }

private:
  std::unordered_set<std::string> used_;
  std::unordered_map<std::string, int> next_; ///< repeated name -> next suffix to try
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_DEF_NAME_HPP
