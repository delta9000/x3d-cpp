#include "c_api_internal.hpp"

#include "NavigationSystem.hpp"

#include <cmath>

using namespace x3d::c_api;

namespace {

runtime::NavigationSystem &navigationOf(const x3d_session &session) {
  const auto &nav = session.runtime->navigation();
  require(bool(nav), X3D_ERR_UNSUPPORTED, "session was created without X3D_INTERACTION_NAVIGATION");
  return *nav;
}

void requireKeys(const x3d_session &session) {
  require(session.interaction & X3D_INTERACTION_SENSORS, X3D_ERR_UNSUPPORTED,
          "session was created without X3D_INTERACTION_SENSORS");
}

const std::vector<sdk::ViewpointDesc> &viewpointsOf(const x3d_session &session) {
  // A callback of a running operation sees the scene change without a call.
  if (!session.viewpoints || session.busy)
    session.viewpoints = session.runtime->context().sceneViewpoints();
  return *session.viewpoints;
}

const sdk::ViewpointDesc &viewpointAt(const x3d_session &session, size_t index) {
  const auto &views = viewpointsOf(session);
  require(index < views.size(), X3D_ERR_NOT_FOUND, "viewpoint index is out of range");
  return views[index];
}

x3d_nav_mode navModeOf(runtime::NavigationMode mode) {
  switch (mode) {
  case runtime::NavigationMode::None: return X3D_NAV_MODE_NONE;
  case runtime::NavigationMode::Examine: return X3D_NAV_MODE_EXAMINE;
  case runtime::NavigationMode::Fly: return X3D_NAV_MODE_FLY;
  case runtime::NavigationMode::Walk: return X3D_NAV_MODE_WALK;
  case runtime::NavigationMode::Lookat: return X3D_NAV_MODE_LOOKAT;
  case runtime::NavigationMode::Explore: return X3D_NAV_MODE_EXPLORE;
  }
  return X3D_NAV_MODE_NONE;
}

// Exactly one well-formed UTF-8 encoded scalar value, NUL-terminated.
bool oneCodePoint(const char *text) {
  const auto *p = reinterpret_cast<const unsigned char *>(text);
  const unsigned char lead = p[0];
  std::size_t length = 0;
  uint32_t cp = 0;
  if (lead < 0x80) { length = 1; cp = lead; }
  else if (lead >= 0xC2 && lead <= 0xDF) { length = 2; cp = lead & 0x1Fu; }
  else if (lead >= 0xE0 && lead <= 0xEF) { length = 3; cp = lead & 0x0Fu; }
  else if (lead >= 0xF0 && lead <= 0xF4) { length = 4; cp = lead & 0x07u; }
  else return false;
  for (std::size_t i = 1; i < length; ++i) {
    if ((p[i] & 0xC0u) != 0x80u) return false;
    cp = (cp << 6) | (p[i] & 0x3Fu);
  }
  const uint32_t minimum[] = {0, 0, 0x80, 0x800, 0x10000};
  return lead != 0 && p[length] == 0 && cp >= minimum[length] && cp <= 0x10FFFF &&
         (cp < 0xD800 || cp > 0xDFFF);
}

bool finite(const float *v, std::size_t n) {
  return std::all_of(v, v + n, [](float x) { return std::isfinite(x); });
}

} // namespace

extern "C" {

x3d_status x3d_session_set_layer_rays(x3d_session *pointer, const x3d_layer_ray *rays, size_t count) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    require(session.interaction != 0, X3D_ERR_UNSUPPORTED, "session was created without interaction");
    require(rays || !count, X3D_ERR_ARGUMENT, "layer rays are null");
    std::vector<runtime::PointerState::LayerRay> layerRays;
    const auto layers = count ? session.runtime->extractor().layers()
                              : std::vector<runtime::extract::LayerDesc>{};
    for (size_t i = 0; i < count; ++i) {
      const auto in = givenAt(rays, i);
      const auto layer = std::ranges::find(layers, in.layer, &runtime::extract::LayerDesc::ordinal);
      require(layer != layers.end(), X3D_ERR_ARGUMENT, "no layer has this ordinal");
      require(finite(in.ray_origin, 3) && finite(in.ray_direction, 3) &&
                  in.pick_distance >= 0, // refuses NaN
              X3D_ERR_ARGUMENT, "a layer ray must be finite and its pick distance not negative");
      layerRays.push_back({layer->node,
                           {{in.ray_origin[0], in.ray_origin[1], in.ray_origin[2]},
                            {in.ray_direction[0], in.ray_direction[1], in.ray_direction[2]}},
                           in.pick_distance});
    }
    session.runtime->context().setPointerLayerRays(std::move(layerRays));
  });
}

x3d_status x3d_session_set_pointer(x3d_session *pointer, const x3d_pointer *input) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    const auto in = given(&required(input));
    require(session.interaction != 0, X3D_ERR_UNSUPPORTED, "session was created without interaction");
    require(std::isfinite(in.screen_x) && std::isfinite(in.screen_y) &&
                finite(in.ray_origin, 3) && finite(in.ray_direction, 3),
            X3D_ERR_ARGUMENT, "pointer position and ray must be finite");
    auto &ctx = session.runtime->context();
    ctx.setPointerScreen(in.screen_x, in.screen_y);
    ctx.setPointer(sdk::Ray{{in.ray_origin[0], in.ray_origin[1], in.ray_origin[2]},
                            {in.ray_direction[0], in.ray_direction[1], in.ray_direction[2]}});
    ctx.setPointerModifiers(in.modifiers & (X3D_MODIFIER_SHIFT | X3D_MODIFIER_CTRL | X3D_MODIFIER_ALT));
    // The button change is queued with the state of this call, presence included.
    ctx.setPointerPresent(in.present != 0);
    ctx.setPointerButton(in.button != 0);
  });
}

x3d_status x3d_session_set_window_pointer(x3d_session *pointer, const x3d_window_pointer *input) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    const auto in = given(&required(input));
    require(session.interaction != 0, X3D_ERR_UNSUPPORTED, "session was created without interaction");
    require(std::isfinite(in.x) && std::isfinite(in.y), X3D_ERR_ARGUMENT, "pointer position must be finite");
    session.runtime->setPointer({in.x, in.y, in.present != 0, in.button != 0, in.modifiers});
  });
}

x3d_status x3d_session_set_nav_key(x3d_session *pointer, x3d_nav_key key, uint8_t down) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    (void)navigationOf(session);
    require(key >= X3D_NAV_KEY_FORWARD && key <= X3D_NAV_KEY_RIGHT, X3D_ERR_ARGUMENT,
            "unknown navigation key");
    session.runtime->context().keys().setKey(key, down != 0);
  });
}

x3d_status x3d_session_key_character(x3d_session *pointer, const char *utf8, uint8_t down) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    requireKeys(session);
    require(utf8 && oneCodePoint(utf8), X3D_ERR_ARGUMENT,
            "key character must be one well-formed UTF-8 character");
    session.runtime->context().keys().pushCharacter(utf8, down != 0);
  });
}

x3d_status x3d_session_action_key(x3d_session *pointer, int32_t code, uint8_t down) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    requireKeys(session);
    require(code >= 1 && code <= 20, X3D_ERR_ARGUMENT, "action key codes are 1-20 (Table 21.2)");
    session.runtime->context().keys().pushActionKey(code, down != 0);
  });
}

x3d_status x3d_session_string_key(x3d_session *pointer, x3d_string_key key) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    requireKeys(session);
    switch (key) {
    case X3D_STRING_KEY_TERMINATE: session.runtime->context().keys().pushTerminator(); break;
    case X3D_STRING_KEY_DELETE: session.runtime->context().keys().pushDeletion(); break;
    default: throw Error{X3D_ERR_ARGUMENT, "unknown string key"};
    }
  });
}

x3d_status x3d_session_modifier_key(x3d_session *pointer, int32_t which, uint8_t down) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    requireKeys(session);
    require(which >= 1 && which <= 3, X3D_ERR_ARGUMENT, "modifier is 1 shift, 2 control or 3 alt");
    session.runtime->context().keys().pushModifierKey(which, down != 0);
  });
}

x3d_status x3d_session_advance_viewer(x3d_session *pointer, double seconds) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    require(std::isfinite(seconds) && seconds >= 0, X3D_ERR_ARGUMENT,
            "viewer time must be finite and not negative");
    session.runtime->context().advanceViewer(seconds);
  });
}

x3d_status x3d_session_nav_zoom(x3d_session *pointer, float amount) {
  return boundary([&] {
    require(std::isfinite(amount), X3D_ERR_ARGUMENT, "zoom must be finite");
    navigationOf(checkedSession(pointer)).zoom(amount);
  });
}

x3d_status x3d_session_nav_pan(x3d_session *pointer, float dx, float dy) {
  return boundary([&] {
    require(std::isfinite(dx) && std::isfinite(dy), X3D_ERR_ARGUMENT, "pan must be finite");
    navigationOf(checkedSession(pointer)).pan(dx, dy);
  });
}

x3d_status x3d_session_nav_move(x3d_session *pointer, float forward, float right, float up) {
  return boundary([&] {
    require(std::isfinite(forward) && std::isfinite(right) && std::isfinite(up),
            X3D_ERR_ARGUMENT, "move must be finite");
    navigationOf(checkedSession(pointer)).setMove(forward, right, up);
  });
}

x3d_status x3d_session_nav_look_delta(x3d_session *pointer, float right, float up) {
  return boundary([&] {
    require(std::isfinite(right) && std::isfinite(up), X3D_ERR_ARGUMENT, "look delta must be finite");
    navigationOf(checkedSession(pointer)).lookDelta(right, up);
  });
}

x3d_status x3d_session_nav_look(x3d_session *pointer, float right, float up) {
  return boundary([&] {
    require(std::isfinite(right) && std::isfinite(up), X3D_ERR_ARGUMENT, "look must be finite");
    navigationOf(checkedSession(pointer)).setLook(right, up);
  });
}

x3d_status x3d_session_nav_view_all(x3d_session *pointer) {
  return boundary([&] { navigationOf(checkedSession(pointer)).viewAll(); });
}

x3d_status x3d_session_nav_view_object(x3d_session *pointer) {
  return boundary([&] { navigationOf(checkedSession(pointer)).viewObject(); });
}

x3d_status x3d_session_nav_level(x3d_session *pointer) {
  return boundary([&] { navigationOf(checkedSession(pointer)).levelView(); });
}

x3d_status x3d_session_set_nav_speed(x3d_session *pointer, float scale) {
  return boundary([&] {
    auto &nav = navigationOf(checkedSession(pointer));
    require(std::isfinite(scale) && scale > 0, X3D_ERR_ARGUMENT,
            "speed scale must be positive and finite");
    nav.setSpeedScale(scale);
  });
}

x3d_status x3d_session_set_nav_collision(x3d_session *pointer, uint8_t on) {
  return boundary([&] { navigationOf(checkedSession(pointer)).setCollision(on != 0); });
}

x3d_status x3d_session_set_nav_orbit_scene(x3d_session *pointer, uint8_t on) {
  return boundary([&] { navigationOf(checkedSession(pointer)).setOrbitScene(on != 0); });
}

x3d_status x3d_session_nav_reset(x3d_session *pointer) {
  return boundary([&] { navigationOf(checkedSession(pointer)).resetView(); });
}

x3d_status x3d_session_view_offset(const x3d_session *pointer, float *out16) {
  return boundary([&] {
    const auto &m = navigationOf(checkedSession(pointer)).viewOffset().m;
    std::copy(m.begin(), m.end(), &output(out16));
  });
}

x3d_status x3d_session_set_view_offset(x3d_session *pointer, const float *matrix16) {
  return boundary([&] {
    auto &nav = navigationOf(checkedSession(pointer));
    runtime::Mat4 m;
    std::copy(&required(matrix16), matrix16 + 16, m.m.begin());
    require(std::all_of(m.m.begin(), m.m.end(), [](float v) { return std::isfinite(v); }),
            X3D_ERR_ARGUMENT, "view offset must be finite");
    nav.setViewOffset(m);
  });
}

x3d_status x3d_session_set_viewer_pose(x3d_session *pointer, const float *matrix16) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    requireIdle(session);
    auto &ctx = session.runtime->context();
    if (!matrix16) return ctx.clearViewerWorldPose();
    runtime::Mat4 pose;
    std::copy_n(matrix16, pose.m.size(), pose.m.begin());
    require(ctx.setViewerWorldPose(pose), X3D_ERR_ARGUMENT, "viewer pose must be finite and rigid");
  });
}

x3d_status x3d_session_set_nav_mode(x3d_session *pointer, x3d_nav_mode mode) {
  return boundary([&] {
    auto &nav = navigationOf(checkedSession(pointer));
    using M = runtime::NavigationMode;
    switch (mode) {
    case X3D_NAV_MODE_SCENE: nav.setForcedMode(std::nullopt); break;
    case X3D_NAV_MODE_NONE: nav.setForcedMode(M::None); break;
    case X3D_NAV_MODE_EXAMINE: nav.setForcedMode(M::Examine); break;
    case X3D_NAV_MODE_FLY: nav.setForcedMode(M::Fly); break;
    case X3D_NAV_MODE_WALK: nav.setForcedMode(M::Walk); break;
    case X3D_NAV_MODE_LOOKAT: nav.setForcedMode(M::Lookat); break;
    case X3D_NAV_MODE_EXPLORE: nav.setForcedMode(M::Explore); break;
    default: throw Error{X3D_ERR_ARGUMENT, "unknown navigation mode"};
    }
  });
}

x3d_status x3d_session_navigation(const x3d_session *pointer, x3d_navigation_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &session = checkedSession(pointer);
    const auto state = session.runtime->navigationState();
    const auto &nav = session.runtime->navigation();
    result.mode = nav ? navModeOf(nav->activeMode()) : x3d_nav_mode{X3D_NAV_MODE_NONE};
    result.speed = state.speed;
    std::copy_n(state.avatarSize, 3, result.avatar_size);
    result.visibility_limit = state.visibilityLimit;
    result.near_distance = state.nearDistance;
    result.far_distance = state.farDistance;
    result.bound_viewpoint = state.boundViewpoint;
    for (const auto mode : runtime::kNavigationModes)
      if (state.offered & runtime::navigationModeBit(mode)) result.offered_modes |= 1u << navModeOf(mode);
  });
}

x3d_status x3d_session_viewpoint_count(const x3d_session *pointer, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    result = viewpointsOf(session).size();
  });
}

x3d_status x3d_session_viewpoint_at(const x3d_session *pointer, size_t index,
                                    x3d_viewpoint_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    auto &session = checkedSession(pointer);
    const auto &view = viewpointAt(session, index);
    const auto node = session.runtime->context().sceneNodeRef(view.node);
    require(node != nullptr, X3D_ERR_INTERNAL, "viewpoint is not in the scene");
    result = {handleFor(session, node), session.text.transient(view.description).c_str(),
              viewOf(session.text.name(node->nodeTypeName())),
              static_cast<uint8_t>(session.runtime->context().boundViewpoint() == node.get()),
              viewOf(session.text.transient(node->getDEF())),
              {}};
    std::copy(std::begin(view.worldPose.m), std::end(view.worldPose.m), result.pose);
  });
}

x3d_status x3d_session_viewpoint_group_count(const x3d_session *pointer, size_t index,
                                             size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    const auto &view = viewpointAt(session, index);
    result = view.groups.size();
  });
}

x3d_status x3d_session_viewpoint_group_at(const x3d_session *pointer, size_t index, size_t depth,
                                       x3d_viewpoint_group_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    auto &session = checkedSession(pointer);
    const auto &view = viewpointAt(session, index);
    auto &ctx = session.runtime->context();
    const auto &groups = view.groups;
    require(depth < groups.size(), X3D_ERR_NOT_FOUND, "viewpoint group depth is out of range");
    const auto &group = groups[depth];
    const auto node = ctx.sceneNodeRef(group.node);
    require(node != nullptr, X3D_ERR_INTERNAL, "viewpoint group is not in the scene");
    result = {handleFor(session, node), session.text.transient(group.description).c_str(),
              static_cast<uint8_t>(group.displayed), static_cast<uint8_t>(group.inRange),
              static_cast<uint8_t>(group.retainUserOffsets)};
  });
}

x3d_status x3d_session_bind_viewpoint(x3d_session *pointer, size_t index) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    const auto &view = viewpointAt(session, index);
    require(view.usable, X3D_ERR_ARGUMENT,
            "viewpoint is in a ViewpointGroup the viewer is outside of");
    const auto node = session.runtime->context().sceneNodeRef(view.node);
    require(node != nullptr, X3D_ERR_INTERNAL, "viewpoint is not in the scene");
    session.pending.push_back({handleFor(session, node), "set_bind",
                               runtime::FieldValue::of(x3d::core::X3DFieldType::SFBool, true), true});
  });
}

x3d_status x3d_session_change_viewpoint(x3d_session *pointer, x3d_viewpoint_step step, int32_t layer) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    using Step = runtime::X3DExecutionContext::ViewpointStep;
    x3d_session::PendingEvent entry;
    switch (step) {
    case X3D_VIEWPOINT_FIRST: entry.step = Step::First; break;
    case X3D_VIEWPOINT_LAST: entry.step = Step::Last; break;
    case X3D_VIEWPOINT_NEXT: entry.step = Step::Next; break;
    case X3D_VIEWPOINT_PREVIOUS: entry.step = Step::Previous; break;
    default: throw Error{X3D_ERR_ARGUMENT, "unknown viewpoint step"};
    }
    if (layer != -1) {
      require(session.runtime->context().hasLayer(layer), X3D_ERR_NOT_FOUND, "no layer has this id");
      entry.layer = layer;
    }
    session.pending.push_back(std::move(entry));
  });
}

} // extern "C"
