#include "c_api_internal.hpp"

#include <cmath>

using namespace x3d::c_api;

namespace {

// Issue a tracked identity even for an anonymous or scope-local node.
const x3d_node *pathHandle(const x3d_session &session, const sdk::X3DNode *node) {
  const auto &ctx = session.runtime->context();
  if (!node || ctx.isStaticDescendant(node)) return nullptr;
  const auto owner = ctx.sceneNodeRef(node);
  return owner ? handleFor(session, owner) : nullptr;
}

x3d_pick_step stepOf(const x3d_session &session, const sdk::PickPathStep &step) {
  x3d_pick_step out{};
  out.node = pathHandle(session, step.node);
  out.field = viewOf(step.field);
  out.index = step.index;
  if (!out.node) return out;
  out.def = viewOf(step.node->getDEF());
  out.enters_inline = step.inlineScene != nullptr;
  if (step.protoInstance) out.proto_name = viewOf(step.protoInstance->name);
  return out;
}

} // namespace

extern "C" {

x3d_status x3d_session_pointer_target(const x3d_session *pointer, x3d_pointer_target *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    auto &session = checkedSession(pointer);
    const auto target = session.runtime->pointerTarget();
    result.description = session.text.transient(target.description).c_str();
    result.hit = target.hit;
    result.sensor = target.sensor;
    result.anchor = target.anchor;
    copy3(result.point, target.point);
  });
}

x3d_status x3d_session_pick(const x3d_session *pointer, uint32_t view_index,
                            const x3d_pick_query *query_in, x3d_pick_hit *hits, size_t hit_size,
                            size_t capacity, size_t *count) {
  return boundary([&] {
    auto &total = output(count);
    require(hits || !capacity, X3D_ERR_ARGUMENT, "hit buffer is null");
    require(hit_size || !capacity, X3D_ERR_ARGUMENT, "hit size is zero");
    const auto &session = checkedSession(pointer);
    const auto view = drawView(session, view_index);
    const auto query = given(query_in);
    std::optional<sdk::Ray> bearing;
    switch (query.source) {
    case X3D_PICK_POINTER: break;
    case X3D_PICK_RAY: {
      const auto vector = [](const float v[3]) {
        require(std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]),
                X3D_ERR_ARGUMENT, "ray must be finite");
        return x3d::core::SFVec3f{v[0], v[1], v[2]};
      };
      bearing = sdk::Ray{vector(query.ray.origin), vector(query.ray.direction)};
      const auto &d = bearing->direction;
      require(d.x != 0 || d.y != 0 || d.z != 0, X3D_ERR_ARGUMENT, "ray direction is zero");
      break;
    }
    case X3D_PICK_PIXEL:
      require(view.has_value(), X3D_ERR_ARGUMENT, "a pixel pick needs a view");
      require(std::isfinite(query.x) && std::isfinite(query.y), X3D_ERR_ARGUMENT,
              "pixel must be finite");
      break;
    default: throw Error{X3D_ERR_ARGUMENT, "unknown pick source"};
    }
    const auto picks = query.source == X3D_PICK_PIXEL
        ? session.runtime->pickPixel(*view, query.x, query.y, capacity)
        : session.runtime->pickAll(bearing, capacity, view);
    require(!picks.budgetExceeded, X3D_ERR_LIMIT, "pick traversal exceeded its visit limit");
    auto &steps = session.pickSteps;
    steps.clear();
    size_t length = 0;
    for (const auto &hit : picks.hits) length += hit.steps.size();
    steps.reserve(length); // Keep every returned path stable while filling later hits.
    auto *at = reinterpret_cast<unsigned char *>(hits);
    for (const auto &hit : picks.hits) {
      x3d_pick_hit out{};
      out.item_id = session.liveItems.contains(hit.itemId) ? hit.itemId : UINT32_MAX;
      out.triangle_index = hit.triangleIndex;
      copy3(out.barycentric, hit.barycentric);
      out.distance = hit.distance;
      copy3(out.point, hit.point);
      copy3(out.normal, hit.normal);
      out.geometry = pathHandle(session, hit.geometry);
      out.path_count = hit.steps.size();
      out.path = steps.data() + steps.size();
      for (const auto &step : hit.steps) steps.push_back(stepOf(session, step));
      out.shape = steps.back().node;
      std::memset(at, 0, hit_size);
      std::memcpy(at, &out, std::min(hit_size, sizeof out));
      at += hit_size;
    }
    total = picks.total;
  });
}

x3d_status x3d_session_item_path(const x3d_session *pointer, uint32_t id, const x3d_pick_step **path,
                                 size_t *count) {
  return boundary([&] {
    auto &result = output(path);
    auto &total = output(count);
    const auto &session = checkedSession(pointer);
    checkedItem(session, id);
    const auto steps = session.runtime->itemPath(id);
    require(!steps.empty(), X3D_ERR_DETACHED, "the item's node has left the scene or moved since the last extraction");
    session.itemSteps.clear();
    session.itemSteps.reserve(steps.size());
    for (const auto &step : steps) session.itemSteps.push_back(stepOf(session, step));
    result = session.itemSteps.data();
    total = session.itemSteps.size();
  });
}

} // extern "C"
