// VRML97 field and event names shared by the reader and writer.
#ifndef X3D_VRML97_DIALECT_HPP
#define X3D_VRML97_DIALECT_HPP

#include <string>
#include <string_view>

namespace x3d::nodes { class X3DNode; }

namespace x3d::codec::vrml97 {

void applyDefaults(nodes::X3DNode &node);

inline std::string mapFieldName(std::string_view node, std::string_view token,
                                bool toVrml97 = false) {
  struct Alias {
    std::string_view node, vrml, x3d;
  };
  // ISO/IEC 14772-1 clauses 6.8, 6.26 and 6.46.
  constexpr Alias aliases[] = {
      {"Collision", "collide", "enabled"},
      {"LOD", "level", "children"},
      {"Switch", "choice", "children"},
  };
  for (const auto &alias : aliases) {
    if (node != alias.node)
      continue;
    const auto from = toVrml97 ? alias.x3d : alias.vrml;
    const auto to = std::string(toVrml97 ? alias.vrml : alias.x3d);
    if (token == from)
      return to;
    if (token.starts_with("set_") && token.substr(4) == from)
      return "set_" + to;
    if (token.ends_with("_changed") && token.substr(0, token.size() - 8) == from)
      return to + "_changed";
  }
  return std::string(token);
}

} // namespace x3d::codec::vrml97

#endif
