// Which MFString fields hold urls, and writing them through
// WriterOptions::mapUrl. namespace x3d::codec.
#ifndef X3D_CODECS_URL_LISTS_HPP
#define X3D_CODECS_URL_LISTS_HPP

#include "WriterOptions.hpp"
#include "x3d/core/X3DReflection.hpp"

#include <any>
#include <string>
#include <string_view>
#include <vector>

namespace x3d::runtime {
class X3DDocument;
struct ProtoDeclaration;
class ProtoInstance;
} // namespace x3d::runtime

namespace x3d::codec {

/// Standard url lists are named url, or end in Url (Background and GeoLOD).
inline bool isUrlListField(std::string_view name) {
  return name == "url" || name.ends_with("Url");
}

/// What a document does with a url list.
enum class UrlUse { None, Link, Resource };

/// Link is an Anchor's url. No type stands for any other node.
inline UrlUse urlUse(std::string_view nodeType, std::string_view field) {
  if (!isUrlListField(field)) return UrlUse::None;
  return nodeType == "Anchor" ? UrlUse::Link : UrlUse::Resource;
}
/// The same for an interface field, which may have any name and reach a url
/// list through IS.
UrlUse urlUse(const runtime::ProtoDeclaration &declaration, const std::string &name);
UrlUse urlUse(const runtime::ProtoInstance &instance, const std::string &name);

inline bool usesUrls(const WriterOptions &options) { return options.mapUrl || options.seeResourceUrls; }

/// The url lists a document loads something from, in the order a writer meets
/// them. An entry is as the document has it.
std::vector<std::vector<std::string>> resourceUrls(const runtime::X3DDocument &document);

std::vector<std::string> mappedUrls(const WriterOptions &options, std::vector<std::string> urls,
                                    UrlUse use = UrlUse::Resource);

/// `value`, mapped where it is a url list.
template <class Classify>
std::any mappedUrls(const WriterOptions &options, core::X3DFieldType type, std::any value,
                    Classify &&classify) {
  if (usesUrls(options) && type == core::X3DFieldType::MFString)
    if (auto *urls = std::any_cast<std::vector<std::string>>(&value))
      if (const UrlUse use = classify(); use != UrlUse::None)
        *urls = mappedUrls(options, std::move(*urls), use);
  return value;
}

} // namespace x3d::codec

#endif // X3D_CODECS_URL_LISTS_HPP
