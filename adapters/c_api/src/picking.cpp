#include "c_api_internal.hpp"

#include <cmath>

using namespace x3d::c_api;

extern "C" {

x3d_status x3d_session_pointer_target(const x3d_session *pointer, x3d_pointer_target *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    result = {};
    session.targetDescription.clear();
    result.description = session.targetDescription.c_str();
    auto &ctx = session.runtime->context();
    if (!ctx.pointerState().present) return;
    const auto pick = ctx.pickPointer();
    if (!pick.hit) return;
    result.hit = 1;
    result.point[0] = pick.point.x;
    result.point[1] = pick.point.y;
    result.point[2] = pick.point.z;
    if (ctx.pointerReservedForNavigation()) return;
    const auto targets = session.runtime->interactionTargets(pick);
    result.sensor = !targets.sensors.empty();
    if (targets.anchor && targets.sensors.empty()) {
      result.anchor = 1;
      session.targetDescription =
          sdk::readField<x3d::core::SFString>(*targets.anchor, "description").value_or("");
      result.description = session.targetDescription.c_str();
    }
  });
}

static x3d_status pick(const x3d_session *pointer, std::optional<std::size_t> view,
                       const x3d_ray *ray, x3d_pick_hit *hits, size_t capacity, size_t *count) {
  return boundary([&] {
    auto &total = output(count);
    require(hits || !capacity, X3D_ERR_ARGUMENT, "hit buffer is null");
    const auto &session = checkedSession(pointer);
    require(!view || session.runtime->context().viewEye(*view), X3D_ERR_ARGUMENT, "view has no eye");
    std::optional<sdk::Ray> bearing;
    if (ray) {
      const auto vector = [](const float v[3]) {
        require(std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]),
                X3D_ERR_ARGUMENT, "ray must be finite");
        return x3d::core::SFVec3f{v[0], v[1], v[2]};
      };
      bearing = sdk::Ray{vector(ray->origin), vector(ray->direction)};
      const auto &d = bearing->direction;
      require(d.x != 0 || d.y != 0 || d.z != 0, X3D_ERR_ARGUMENT, "ray direction is zero");
    }
    const auto picks = session.runtime->pickAll(bearing, capacity, view);
    require(!picks.budgetExceeded, X3D_ERR_LIMIT, "pick traversal exceeded its visit limit");
    const auto &ctx = session.runtime->context();
    const auto handle = [&](const sdk::X3DNode *node) -> const x3d_node * {
      if (!node || ctx.isStaticDescendant(node)) return nullptr;
      // Issue a tracked identity even for an anonymous or scope-local node.
      auto owner = ctx.sceneNodeRef(node);
      return owner ? handleFor(session, owner) : nullptr;
    };
    auto &steps = session.pickSteps;
    steps.clear();
    size_t length = 0;
    for (const auto &hit : picks.hits) length += hit.steps.size();
    steps.reserve(length); // Keep every returned path stable while filling later hits.
    for (const auto &hit : picks.hits) {
      auto &out = *hits++;
      out = {};
      out.item_id = session.liveItems.contains(hit.itemId) ? hit.itemId : UINT32_MAX;
      out.triangle_index = hit.triangleIndex;
      copy3(out.barycentric, hit.barycentric);
      out.distance = hit.distance;
      copy3(out.point, hit.point);
      copy3(out.normal, hit.normal);
      out.geometry = handle(hit.geometry);
      out.path_count = hit.steps.size();
      out.path = steps.data() + steps.size();
      for (const auto &step : hit.steps) {
        auto &entry = steps.emplace_back();
        entry.node = handle(step.node);
        entry.field = viewOf(step.field);
        entry.index = step.index;
        if (!entry.node) continue;
        entry.def = viewOf(step.node->getDEF());
        entry.enters_inline = step.inlineScene != nullptr;
        if (step.protoInstance) entry.proto_name = viewOf(step.protoInstance->name);
      }
      out.shape = steps.back().node;
    }
    total = picks.total;
  });
}

x3d_status x3d_session_pick(const x3d_session *session, const x3d_ray *ray,
                            x3d_pick_hit *hits, size_t capacity, size_t *count) {
  return pick(session, std::nullopt, ray, hits, capacity, count);
}

x3d_status x3d_session_pick_view(const x3d_session *session, uint32_t view, const x3d_ray *ray,
                                 x3d_pick_hit *hits, size_t capacity, size_t *count) {
  return pick(session, view, ray, hits, capacity, count);
}

} // extern "C"
