#pragma once

#include "c_api_test.h"

#include <algorithm>
#include <string>
#include <vector>

namespace c_api_test {

// script_call_budget_ms for tests that do not test the budget. The default is
// 2 s of wall-clock time, so a machine that stalls can end a correct Script.
inline constexpr uint32_t kPatientScriptBudgetMs = 60000;

// One x3d_view per column-major matrix in `matrices`.
inline std::vector<x3d_view> viewsOf(const float *matrices, uint32_t count,
                                     x3d_clip_depth depth = X3D_CLIP_GL,
                                     const x3d_view_eye *eyes = nullptr, uint32_t width = 0,
                                     uint32_t height = 0) {
  std::vector<x3d_view> views(count);
  for (uint32_t i = 0; i < count; ++i) {
    auto &view = views[i];
    view.struct_size = sizeof view;
    view.clip_depth = depth;
    std::copy_n(matrices + 16 * i, 16, view.world_to_clip);
    if (eyes) {
      view.has_eye = 1;
      view.eye = eyes[i];
    }
    view.width = width;
    view.height = height;
  }
  return views;
}

inline x3d_status setViews(x3d_session *session, const std::vector<x3d_view> &views) {
  return x3d_session_set_views(session, views.data(), static_cast<uint32_t>(views.size()));
}

inline x3d_status visibleItems(const x3d_session *session, const std::vector<x3d_view> &views,
                               uint16_t *masks, size_t capacity, size_t *count) {
  return x3d_session_visible_items(session, views.data(), static_cast<uint32_t>(views.size()),
                                   masks, capacity, count);
}

// Pick along `ray`, or with the current pointer without one.
inline x3d_status pick(const x3d_session *session, const x3d_ray *ray, x3d_pick_hit *hits,
                       size_t capacity, size_t *count, uint32_t view = X3D_VIEW_NONE) {
  x3d_pick_query query{};
  query.struct_size = sizeof query;
  if (ray) {
    query.source = X3D_PICK_RAY;
    query.ray = *ray;
  }
  return x3d_session_pick(session, view, ray ? &query : nullptr, hits, sizeof *hits, capacity, count);
}

inline x3d_status pickPixel(const x3d_session *session, uint32_t view, float x, float y,
                            x3d_pick_hit *hits, size_t capacity, size_t *count) {
  x3d_pick_query query{};
  query.struct_size = sizeof query;
  query.source = X3D_PICK_PIXEL;
  query.x = x;
  query.y = y;
  return x3d_session_pick(session, view, &query, hits, sizeof *hits, capacity, count);
}

inline std::string textOf(const x3d_buffer &buffer) {
  return {buffer.data, buffer.data + buffer.size};
}

} // namespace c_api_test
