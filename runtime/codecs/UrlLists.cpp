#include "UrlLists.hpp"

#include "X3DDocument.hpp"
#include "X3DProto.hpp"
#include "XmlWriter.hpp"

#include <algorithm>
#include <set>
#include <utility>

namespace x3d::codec {
namespace {

// Each field of a declaration is looked at once, however often it is nested.
using Seen = std::set<std::pair<const runtime::ProtoDeclaration *, std::string>>;

// What loads something counts over what only links.
UrlUse reached(const runtime::ProtoDeclaration &declaration, const std::string &name, Seen &seen) {
  if (!seen.emplace(&declaration, name).second) return UrlUse::None;
  UrlUse use = UrlUse::None;
  const auto add = [&](UrlUse other) { use = std::max(use, other); };
  for (const auto &c : declaration.body.isConnections)
    if (c.protoField == name) add(urlUse(c.node ? c.node->nodeTypeName() : std::string_view{}, c.nodeField));
  for (const auto &nested : declaration.body.nestedInstances)
    for (const auto &c : nested.isConnections)
      if (c.protoField == name)
        add(nested.declaration ? reached(*nested.declaration, c.nodeField, seen) : urlUse("", c.nodeField));
  return use;
}

} // namespace

UrlUse urlUse(const runtime::ProtoDeclaration &declaration, const std::string &name) {
  Seen seen;
  const UrlUse use = reached(declaration, name, seen);
  return use == UrlUse::None ? urlUse("", name) : use;
}

UrlUse urlUse(const runtime::ProtoInstance &instance, const std::string &name) {
  return instance.declaration ? urlUse(*instance.declaration, name) : urlUse("", name);
}

std::vector<std::vector<std::string>> resourceUrls(const runtime::X3DDocument &document) {
  std::vector<std::vector<std::string>> lists;
  WriterOptions options;
  options.seeResourceUrls = [&lists](const std::vector<std::string> &urls) {
    if (!urls.empty()) lists.push_back(urls);
  };
  (void)XmlWriter(options).writeDocument(document);
  return lists;
}

std::vector<std::string> mappedUrls(const WriterOptions &options, std::vector<std::string> urls, UrlUse use) {
  if (options.seeResourceUrls && use == UrlUse::Resource) options.seeResourceUrls(urls);
  if (options.mapUrl)
    for (auto &url : urls)
      if (auto mapped = options.mapUrl(url)) url = std::move(*mapped);
  return urls;
}

} // namespace x3d::codec
