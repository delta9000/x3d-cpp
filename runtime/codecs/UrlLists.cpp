#include "UrlLists.hpp"

#include "X3DProto.hpp"

#include <algorithm>
#include <set>
#include <utility>

namespace x3d::codec {
namespace {

// Each field of a declaration is looked at once, however often it is nested.
using Seen = std::set<std::pair<const runtime::ProtoDeclaration *, std::string>>;

bool reachesUrls(const runtime::ProtoDeclaration &declaration, const std::string &name, Seen &seen) {
  if (isUrlListField(name)) return true;
  if (!seen.emplace(&declaration, name).second) return false;
  const auto &body = declaration.body;
  return std::ranges::any_of(body.isConnections, [&](const auto &c) {
           return c.protoField == name && isUrlListField(c.nodeField);
         }) ||
         std::ranges::any_of(body.nestedInstances, [&](const auto &nested) {
           return std::ranges::any_of(nested.isConnections, [&](const auto &c) {
             return c.protoField == name &&
                    (nested.declaration ? reachesUrls(*nested.declaration, c.nodeField, seen)
                                        : isUrlListField(c.nodeField));
           });
         });
}

} // namespace

bool isUrlListField(const runtime::ProtoDeclaration &declaration, const std::string &name) {
  Seen seen;
  return reachesUrls(declaration, name, seen);
}

bool isUrlListField(const runtime::ProtoInstance &instance, const std::string &name) {
  return instance.declaration ? isUrlListField(*instance.declaration, name) : isUrlListField(name);
}

std::vector<std::string> mappedUrls(const WriterOptions &options, std::vector<std::string> urls) {
  if (options.mapUrl)
    for (auto &url : urls)
      if (auto mapped = options.mapUrl(url)) url = std::move(*mapped);
  return urls;
}

} // namespace x3d::codec
