#include "c_api_internal.hpp"

#include "BrowserState.hpp"

#include <algorithm>

using namespace x3d::c_api;

namespace x3d::c_api {

runtime::RenderingProperties renderingPropertiesOf(const x3d_rendering_properties &properties) {
  const auto in = given(&properties);
  const auto count = [](uint32_t value) { return static_cast<int32_t>(std::min<uint32_t>(value, INT32_MAX)); };
  runtime::RenderingProperties out;
  if (in.shading) out.shading = in.shading;
  out.maxTextureWidth = count(in.max_texture_width);
  out.maxTextureHeight = count(in.max_texture_height);
  out.textureUnits = count(in.texture_units);
  out.colorDepth = count(in.color_depth);
  out.textureMemory = in.texture_memory;
  out.antialiased = in.antialiased != 0;
  return out;
}

void offerOption(runtime::BrowserState &state, const char *name, const char *value) {
  require(name && value && state.offerOption(name, value), X3D_ERR_ARGUMENT,
          "no browser option of ISO/IEC 19775-1 Table 9.2 has this name and value");
}

} // namespace x3d::c_api

extern "C" {

x3d_status x3d_session_description(const x3d_session *pointer, const char **out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    result = session.text.transient(session.runtime->context().browser().description()).c_str();
  });
}

x3d_status x3d_session_set_description(x3d_session *pointer, const char *text) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    const std::string_view given = &required(text);
    require(given.size() <= runtime::BrowserState::kMaxDescription, X3D_ERR_LIMIT,
            "the description is over 64 KiB");
    session.runtime->context().browser().setDescription(std::string(given));
  });
}

x3d_status x3d_session_set_rendering_properties(x3d_session *pointer,
                                                const x3d_rendering_properties *properties) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    session.runtime->context().browser().setRenderingProperties(renderingPropertiesOf(required(properties)));
  });
}

x3d_status x3d_session_set_browser_option(x3d_session *pointer, const char *name, const char *value) {
  return boundary([&] { offerOption(checkedSession(pointer).runtime->context().browser(), name, value); });
}

x3d_status x3d_session_browser_option(const x3d_session *pointer, const char *name, const char **out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    const auto value = session.runtime->context().browser().option(&required(name));
    require(value.has_value(), X3D_ERR_NOT_FOUND, "the host has not declared this browser option");
    result = session.text.transient(*value).c_str();
  });
}

} // extern "C"
