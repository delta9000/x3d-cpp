#ifndef X3D_PARSE_AUTHORED_NAMES_HPP
#define X3D_PARSE_AUTHORED_NAMES_HPP

#include "ForwardUses.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace x3d::runtime {
struct Export;
struct Import;
struct ProtoWarning;
struct ReaderWarning;
struct Route;
} // namespace x3d::runtime

namespace x3d::codec::build {

enum class InterfaceIdentifierSyntax { XmlNameToken, Classic3, Classic4, Vrml97 };

/// Names authored in the current lexical scope, separate from the table of
/// visible names inherited by a prototype body.
class AuthoredNames {
  using Declarations = std::unordered_map<std::string, std::size_t>;
  struct RouteEndpoint {
    std::string name;
    const char *field;
    std::size_t offset;
    std::uint32_t line;
  };
  struct Names {
    std::unordered_set<std::string> prototypes;
    Declarations defs;
    Declarations imports;
    std::vector<RouteEndpoint> pendingRouteEndpoints;
  };

public:
  class LocalScope {
  public:
    explicit LocalScope(AuthoredNames &owner);
    ~LocalScope();
    LocalScope(const LocalScope &) = delete;
    LocalScope &operator=(const LocalScope &) = delete;

  private:
    AuthoredNames &owner_;
    Names parent_;
    ForwardUses::NameScope uses_;
  };

  /// USEs that may come before their DEF.
  ForwardUses &forward() { return forward_; }

  void clear() { names_ = {}; }
  void recordPrototype(const std::string &name, const char *nodeType,
                       std::vector<runtime::ProtoWarning> &warnings);
  void recordDef(const std::string &name, std::size_t offset,
                 std::vector<runtime::ReaderWarning> &warnings);
  void recordRoute(const runtime::Route &route, std::size_t offset);
  void captureImport(runtime::Import statement, std::size_t offset,
                     std::vector<runtime::Import> &imports,
                     std::vector<runtime::ReaderWarning> &warnings);
  /// Check the names once the scope has been read. Drops an IMPORT that names
  /// no Inline of the scope.
  void checkScope(std::vector<runtime::Import> &imports, std::span<runtime::Export> exports,
                  std::vector<runtime::ReaderWarning> &warnings) const;

private:
  std::size_t firstDeclaration(const std::string &name) const;
  Names names_;
  ForwardUses forward_;
};

} // namespace x3d::codec::build

#endif
