#pragma once

#include "doctest/doctest.h"
#include "c_api_test_calls.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace c_api_feed_test_detail {

struct Session {
  x3d_session *session = nullptr;
  std::vector<uint32_t> items;

  explicit Session(const std::string &xml, const x3d_session_options *options = nullptr) {
    x3d_doc *doc = nullptr;
    REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) ==
            X3D_OK);
    REQUIRE(x3d_session_create(&doc, options, &session) == X3D_OK);
    REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
    snapshot();
  }
  ~Session() { x3d_session_destroy(session); }

  void snapshot() {
    x3d_delta *delta = nullptr;
    REQUIRE(x3d_session_snapshot(session, X3D_VIEW_NONE, &delta) == X3D_OK);
    x3d_render_changes changes{};
    REQUIRE(x3d_delta_view(delta, &changes, sizeof changes) == X3D_OK);
    items.assign(changes.added.data, changes.added.data + changes.added.count);
    x3d_delta_free(delta);
  }

  x3d_item_info info(uint32_t id) const {
    x3d_item_info out{};
    REQUIRE(x3d_session_item_info(session, id, &out, sizeof out) == X3D_OK);
    return out;
  }

  static constexpr uint32_t kNone = UINT32_MAX;
  // The first item of `kind`, or kNone.
  uint32_t first(x3d_item_kind kind) const {
    for (uint32_t id : items)
      if (info(id).kind == kind) return id;
    return kNone;
  }
};

} // namespace c_api_feed_test_detail
