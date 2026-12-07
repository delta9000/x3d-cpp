#include "SceneInfo.hpp"

#include <algorithm>
#include <cctype>

namespace x3d::runtime::scene_info {

std::vector<std::pair<FieldAddress, FieldAddress>> routes(X3DExecutionContext &ctx) {
  std::vector<std::pair<FieldAddress, FieldAddress>> out;
  ctx.graph().forEachRoute([&](const FieldAddress &from, const FieldAddress &to) {
    if (ctx.idOf(from.node) && ctx.idOf(to.node)) out.emplace_back(from, to);
  });
  return out;
}

std::vector<Profile> supportedProfiles() {
  return {Profile::Core,       Profile::Interchange, Profile::CADInterchange,
          Profile::Interactive, Profile::Immersive,  Profile::MedicalInterchange,
          Profile::Full};
}

std::string encodingOf(const std::string &url) {
  std::string u = url.substr(0, url.find('?'));
  std::transform(u.begin(), u.end(), u.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  const auto ends = [&](const char *suffix) {
    const std::string s(suffix);
    return u.size() >= s.size() && u.compare(u.size() - s.size(), s.size(), s) == 0;
  };
  if (ends(".gz")) u.resize(u.size() - 3);
  if (ends(".x3d") || ends(".x3dz")) return "XML";
  if (ends(".x3dv") || ends(".x3dvz")) return "VRML";
  if (ends(".wrl") || ends(".wrz")) return "ASCII";
  if (ends(".x3db")) return "BINARY";
  if (ends(".json") || ends(".x3dj")) return "JSON";
  return "NONE";
}

void setMeta(X3DDocument &document, const std::string &name, const std::string &content) {
  auto &meta = document.head.meta;
  std::erase_if(meta, [&](const Meta &m) { return m.name == name; });
  Meta m;
  m.name = name;
  m.content = content;
  meta.push_back(std::move(m));
}

bool removeMeta(X3DDocument &document, const std::string &name) {
  return std::erase_if(document.head.meta, [&](const Meta &m) { return m.name == name; }) != 0;
}

} // namespace x3d::runtime::scene_info
