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
struct ProtoDeclaration;
class ProtoInstance;
} // namespace x3d::runtime

namespace x3d::codec {

/// Standard url lists are named url, or end in Url (Background and GeoLOD).
inline bool isUrlListField(std::string_view name) {
  return name == "url" || name.ends_with("Url");
}

/// The same for an interface field, which may have any name and reach a url
/// list through IS.
bool isUrlListField(const runtime::ProtoDeclaration &declaration, const std::string &name);
bool isUrlListField(const runtime::ProtoInstance &instance, const std::string &name);

std::vector<std::string> mappedUrls(const WriterOptions &options, std::vector<std::string> urls);

/// `value`, mapped where it is a url list.
template <class IsUrlList>
std::any mappedUrls(const WriterOptions &options, core::X3DFieldType type, std::any value,
                    IsUrlList &&isUrlList) {
  if (options.mapUrl && type == core::X3DFieldType::MFString)
    if (auto *urls = std::any_cast<std::vector<std::string>>(&value); urls && isUrlList())
      *urls = mappedUrls(options, std::move(*urls));
  return value;
}

} // namespace x3d::codec

#endif // X3D_CODECS_URL_LISTS_HPP
