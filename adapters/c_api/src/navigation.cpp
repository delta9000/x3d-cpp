#include "c_api_internal.hpp"

#include "GeometryFields.hpp"
#include "NavigationSystem.hpp"
#include "x3d/nodes/NavigationInfo.hpp"
#include "x3d/nodes/X3DViewpointNode.hpp"

#include <cmath>
#include <functional>

using namespace x3d::c_api;
using x3d::core::FieldInfo;

namespace {

runtime::NavigationSystem &navigationOf(const x3d_session &session) {
  const auto &nav = session.runtime->navigation();
  require(bool(nav), X3D_ERR_UNSUPPORTED, "session was created without interactive input");
  return *nav;
}

void requireInteractive(const x3d_session &session) { (void)navigationOf(session); }

// The scene's viewpoints in document order (each node once). Every call walks
// the current scene, so indices from count, enumeration, binding and
// x3d_navigation_data::bound_viewpoint always agree.
std::vector<std::shared_ptr<sdk::X3DNode>> viewpointsOf(const x3d_session &session) {
  std::vector<std::shared_ptr<sdk::X3DNode>> viewpoints;
  std::unordered_set<const sdk::X3DNode *> seen;
  const auto &scene = session.runtime->scene();
  const auto &context = session.runtime->context();
  const auto peers = runtime::protoPeersInSceneOrder(scene);
  std::function<void(const std::shared_ptr<sdk::X3DNode> &, std::size_t)> walk =
      [&](const std::shared_ptr<sdk::X3DNode> &node, std::size_t depth) {
        if (!node || depth >= x3d::kMaxNestingDepth || !seen.insert(node.get()).second) return;
        if (dynamic_cast<const x3d::nodes::X3DViewpointNode *>(node.get()))
          viewpoints.push_back(node);
        runtime::forEachSceneChild(scene.expandedInlineScenes, *node,
            [&](const FieldInfo &, const std::shared_ptr<sdk::X3DNode> &c) { walk(c, depth + 1); });
        const auto placement = peers.find(node.get());
        if (placement != peers.end())
          for (const auto *peer : placement->second) walk(context.sceneNodeRef(peer), depth + 1);
      };
  for (const auto &root : scene.rootNodes) walk(root, 0);
  std::unordered_set<const sdk::X3DNode *> placed;
  for (const auto &[primary, secondaries] : peers)
    placed.insert(secondaries.begin(), secondaries.end());
  for (const auto &peer : scene.protoPeerNodes)
    if (!placed.contains(peer.get())) walk(peer, 0);
  return viewpoints;
}

// The owning pointer of a ViewpointGroup the runtime reported, found in the
// same scene walk viewpointsOf uses.
std::shared_ptr<sdk::X3DNode> sceneNodeOf(const x3d_session &session, const sdk::X3DNode *target) {
  std::shared_ptr<sdk::X3DNode> found;
  std::unordered_set<const sdk::X3DNode *> seen;
  const auto &scene = session.runtime->scene();
  std::function<void(const std::shared_ptr<sdk::X3DNode> &, std::size_t)> walk =
      [&](const std::shared_ptr<sdk::X3DNode> &node, std::size_t depth) {
        if (found || !node || depth >= x3d::kMaxNestingDepth || !seen.insert(node.get()).second)
          return;
        if (node.get() == target) {
          found = node;
          return;
        }
        runtime::forEachSceneChild(scene.expandedInlineScenes, *node,
            [&](const FieldInfo &, const std::shared_ptr<sdk::X3DNode> &c) { walk(c, depth + 1); });
      };
  for (const auto &root : scene.rootNodes) walk(root, 0);
  for (const auto &peer : scene.protoPeerNodes) walk(peer, 0);
  return found;
}

x3d_nav_mode navModeOf(runtime::NavigationMode mode) {
  switch (mode) {
  case runtime::NavigationMode::None: return X3D_NAV_NONE;
  case runtime::NavigationMode::Examine: return X3D_NAV_EXAMINE;
  case runtime::NavigationMode::Fly: return X3D_NAV_FLY;
  case runtime::NavigationMode::Walk: return X3D_NAV_WALK;
  case runtime::NavigationMode::Lookat: return X3D_NAV_LOOKAT;
  case runtime::NavigationMode::Explore: return X3D_NAV_EXPLORE;
  }
  return X3D_NAV_NONE;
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

} // namespace

extern "C" {

x3d_status x3d_session_set_pointer(x3d_session *pointer, const x3d_pointer *input) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    const auto &in = required(input);
    requireInteractive(session);
    const auto finite = [](const float *v, std::size_t n) {
      return std::all_of(v, v + n, [](float x) { return std::isfinite(x); });
    };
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

x3d_status x3d_session_set_nav_key(x3d_session *pointer, x3d_nav_key key, uint8_t down) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    requireInteractive(session);
    require(key >= X3D_NAV_KEY_FORWARD && key <= X3D_NAV_KEY_RIGHT, X3D_ERR_ARGUMENT,
            "unknown navigation key");
    session.runtime->context().setKey(key, down != 0);
  });
}

x3d_status x3d_session_key_character(x3d_session *pointer, const char *utf8, uint8_t down) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    requireInteractive(session);
    require(utf8 && oneCodePoint(utf8), X3D_ERR_ARGUMENT,
            "key character must be one well-formed UTF-8 character");
    session.runtime->context().pushKeyCharacter(utf8, down != 0);
  });
}

x3d_status x3d_session_action_key(x3d_session *pointer, int32_t code, uint8_t down) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    requireInteractive(session);
    require(code >= 1 && code <= 20, X3D_ERR_ARGUMENT, "action key codes are 1-20 (Table 21.2)");
    session.runtime->context().pushActionKey(code, down != 0);
  });
}

x3d_status x3d_session_string_key(x3d_session *pointer, x3d_string_key key) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    requireInteractive(session);
    switch (key) {
    case X3D_STRING_KEY_TERMINATE: session.runtime->context().pushStringTerminator(); break;
    case X3D_STRING_KEY_DELETE: session.runtime->context().pushStringDeletion(); break;
    default: throw Error{X3D_ERR_ARGUMENT, "unknown string key"};
    }
  });
}

x3d_status x3d_session_modifier_key(x3d_session *pointer, int32_t which, uint8_t down) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    requireInteractive(session);
    require(which >= 1 && which <= 3, X3D_ERR_ARGUMENT, "modifier is 1 shift, 2 control or 3 alt");
    session.runtime->context().pushModifierKey(which, down != 0);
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
    navigationOf(checkedSession(pointer))
        .setMove(std::clamp(forward, -1.0f, 1.0f), std::clamp(right, -1.0f, 1.0f),
                 std::clamp(up, -1.0f, 1.0f));
  });
}

x3d_status x3d_session_nav_view_all(x3d_session *pointer) {
  return boundary([&] { navigationOf(checkedSession(pointer)).viewAll(); });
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

x3d_status x3d_session_set_nav_mode(x3d_session *pointer, x3d_nav_mode mode) {
  return boundary([&] {
    auto &nav = navigationOf(checkedSession(pointer));
    using M = runtime::NavigationMode;
    switch (mode) {
    case X3D_NAV_SCENE: nav.setForcedMode(std::nullopt); break;
    case X3D_NAV_NONE: nav.setForcedMode(M::None); break;
    case X3D_NAV_EXAMINE: nav.setForcedMode(M::Examine); break;
    case X3D_NAV_FLY: nav.setForcedMode(M::Fly); break;
    case X3D_NAV_WALK: nav.setForcedMode(M::Walk); break;
    case X3D_NAV_LOOKAT: nav.setForcedMode(M::Lookat); break;
    case X3D_NAV_EXPLORE: nav.setForcedMode(M::Explore); break;
    default: throw Error{X3D_ERR_ARGUMENT, "unknown navigation mode"};
    }
  });
}

x3d_status x3d_session_navigation(const x3d_session *pointer, x3d_navigation_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    auto &ctx = session.runtime->context();
    result = {};
    const auto &nav = session.runtime->navigation();
    result.mode = nav ? navModeOf(nav->activeMode()) : x3d_nav_mode{X3D_NAV_NONE};
    result.speed = 1.0f;
    result.avatar_size[0] = 0.25f;
    result.avatar_size[1] = 1.6f;
    result.avatar_size[2] = 0.75f;
    const auto *info = dynamic_cast<const x3d::nodes::NavigationInfo *>(ctx.boundNavigationInfo());
    const auto offered = runtime::offeredNavigationModes(info);
    for (const auto mode : runtime::kNavigationModes)
      if (offered & runtime::navigationModeBit(mode)) result.offered_modes |= 1u << navModeOf(mode);
    if (info) {
      result.speed = info->getSpeed();
      const auto &avatar = info->getAvatarSize();
      for (std::size_t i = 0; i < 3 && i < avatar.size(); ++i) result.avatar_size[i] = avatar[i];
      result.visibility_limit = info->getVisibilityLimit();
    }
    result.near_distance = result.far_distance = -1.0f;
    result.bound_viewpoint = -1;
    if (const auto *vp = ctx.boundViewpoint()) {
      result.near_distance = runtime::geombounds::getField<float>(*vp, "nearDistance", -1.0f);
      result.far_distance = runtime::geombounds::getField<float>(*vp, "farDistance", -1.0f);
      const auto viewpoints = viewpointsOf(session);
      for (std::size_t i = 0; i < viewpoints.size(); ++i)
        if (viewpoints[i].get() == vp) result.bound_viewpoint = static_cast<int32_t>(i);
    }
  });
}

x3d_status x3d_session_viewpoint_count(const x3d_session *pointer, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    result = viewpointsOf(session).size();
  });
}

x3d_status x3d_session_viewpoint(const x3d_session *pointer, size_t index, x3d_viewpoint_data *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    const auto viewpoints = viewpointsOf(session);
    require(index < viewpoints.size(), X3D_ERR_NOT_FOUND, "viewpoint index is out of range");
    const auto &node = viewpoints[index];
    session.viewpointDescription =
        sdk::readField<x3d::core::SFString>(*node, "description").value_or("");
    session.viewpointType = std::string(node->nodeTypeName());
    result = {handleFor(session, node), session.viewpointDescription.c_str(),
              {session.viewpointType.data(), session.viewpointType.size()},
              static_cast<uint8_t>(session.runtime->context().boundViewpoint() == node.get())};
  });
}

x3d_status x3d_session_viewpoint_group_count(const x3d_session *pointer, size_t index,
                                             size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    const auto viewpoints = viewpointsOf(session);
    require(index < viewpoints.size(), X3D_ERR_NOT_FOUND, "viewpoint index is out of range");
    result = session.runtime->context().viewpointGroupsOf(viewpoints[index].get()).size();
  });
}

x3d_status x3d_session_viewpoint_group(const x3d_session *pointer, size_t index, size_t depth,
                                       x3d_viewpoint_group_data *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    const auto viewpoints = viewpointsOf(session);
    require(index < viewpoints.size(), X3D_ERR_NOT_FOUND, "viewpoint index is out of range");
    auto &ctx = session.runtime->context();
    const auto groups = ctx.viewpointGroupsOf(viewpoints[index].get());
    require(depth < groups.size(), X3D_ERR_NOT_FOUND, "viewpoint group depth is out of range");
    const auto &group = groups[depth];
    const auto node = sceneNodeOf(session, group.node);
    require(node != nullptr, X3D_ERR_INTERNAL, "viewpoint group is not in the scene");
    session.viewpointDescription = group.description;
    result = {handleFor(session, node), session.viewpointDescription.c_str(),
              static_cast<uint8_t>(group.displayed), static_cast<uint8_t>(group.inRange),
              static_cast<uint8_t>(group.retainUserOffsets)};
  });
}

x3d_status x3d_session_bind_viewpoint(x3d_session *pointer, size_t index) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    const auto viewpoints = viewpointsOf(session);
    require(index < viewpoints.size(), X3D_ERR_NOT_FOUND, "viewpoint index is out of range");
    const auto &node = viewpoints[index];
    for (const auto &group : session.runtime->context().viewpointGroupsOf(node.get()))
      require(group.inRange, X3D_ERR_ARGUMENT,
              "viewpoint is in a ViewpointGroup the viewer is outside of");
    session.pending.push_back({handleFor(session, node), "set_bind",
                               runtime::FieldValue::of(x3d::core::X3DFieldType::SFBool, true), true});
  });
}

} // extern "C"
