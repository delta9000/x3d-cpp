// Rules checked on every exported call. c_api_calls.inc lists the functions of
// x3d_c.map, so a call added to the ABI is covered here without an edit.
#include "c_api_feed_test_detail.hpp"

#include <cstddef>
#include <cstring>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <type_traits>
#include <utility>

using c_api_feed_test_detail::Session;

TEST_SUITE_BEGIN("c_api_every_call");

namespace {

constexpr const char *kScene = R"(<X3D profile='Full' version='4.0'><Scene>
  <Viewpoint/><Transform DEF='Root'><Shape><Box/></Shape></Transform>
  <Shape><Text string='"A"'/></Shape>
</Scene></X3D>)";

// For each argument, room for any one output struct and for kCount elements of
// any output array.
constexpr size_t kCount = 64;
constexpr size_t kMaxArguments = 16;
alignas(std::max_align_t) unsigned char scratch[kMaxArguments][1 << 14];

template <class T>
constexpr bool isSession = std::is_same_v<std::remove_const_t<std::remove_pointer_t<T>>, x3d_session>;

// Every argument zero or NULL.
template <class T> T zero() { return T{}; }

// `session` where the call takes one; other pointers are NULL or, with
// `outputs`, zeroed memory, and sizes and capacities match it.
template <class T> T argument(x3d_session *session, bool outputs, size_t index) {
  if constexpr (std::is_pointer_v<T>) {
    if constexpr (isSession<T>) return session;
    else if constexpr (std::is_function_v<std::remove_pointer_t<T>>) return nullptr;
    else return outputs ? reinterpret_cast<T>(scratch[index]) : nullptr;
  } else if constexpr (std::is_same_v<T, size_t>) {
    return outputs ? kCount : 0;
  } else {
    return T{};
  }
}

template <class R, class... Args> R callWithZeros(R (*call)(Args...)) { return call(zero<Args>()...); }

// Frees what a call handed over through the argument at `index`: a buffer, or
// objects whose type has an x3d_*_free function.
template <class T> void release(size_t index) {
  if constexpr (std::is_same_v<T, x3d_buffer *>) {
    x3d_buffer_free(reinterpret_cast<x3d_buffer *>(scratch[index]));
  } else if constexpr (std::is_pointer_v<T> && std::is_pointer_v<std::remove_pointer_t<T>>) {
    using Owned = std::remove_pointer_t<T>;
    const auto offer = [&]<class R, class... Args>(std::string_view name, R (*call)(Args...)) {
      if constexpr (std::is_same_v<R(Args...), void(Owned)>)
        if (name.ends_with("_free"))
          for (size_t i = 0; i < kCount; ++i) call(reinterpret_cast<T>(scratch[index])[i]);
    };
#define X3D_C_CALL(name) offer(#name, &name);
#include "c_api_calls.inc"
#undef X3D_C_CALL
  }
}

template <class... Args>
x3d_status callOn(x3d_session *session, bool outputs, x3d_status (*call)(Args...)) {
  static_assert(sizeof...(Args) <= kMaxArguments);
  std::memset(scratch, 0, sizeof scratch);
  return [&]<size_t... I>(std::index_sequence<I...>) {
    const x3d_status status = call(argument<Args>(session, outputs, I)...);
    (release<Args>(I), ...);
    return status;
  }(std::index_sequence_for<Args...>{});
}

// Hands `visit` every call whose first argument is a session.
template <class Visit> void forEachSessionCall(Visit &&visit) {
  const auto offer = [&]<class R, class... Args>(const char *name, R (*call)(Args...)) {
    if constexpr (std::is_same_v<R, x3d_status> && sizeof...(Args) > 0)
      if constexpr (isSession<std::tuple_element_t<0, std::tuple<Args...>>>) visit(std::string(name), call);
  };
#define X3D_C_CALL(name) offer(#name, &name);
#include "c_api_calls.inc"
#undef X3D_C_CALL
}

// The status of every session call but x3d_session_destroy.
void expectEverySessionCall(x3d_session *session, x3d_status expected,
                            const std::set<std::string> &exempt = {}) {
  int calls = 0;
  forEachSessionCall([&](const std::string &name, auto call) {
    if (name == "x3d_session_destroy" || exempt.contains(name)) return;
    CAPTURE(name);
    CHECK(callOn(session, true, call) == expected);
    ++calls;
  });
  CHECK(calls > 90);
}

} // namespace

TEST_CASE("C API every call refuses or ignores NULL and zero arguments") {
  const std::set<std::string> accepts{"x3d_session_destroy", "x3d_tileset_destroy"};
  const auto check = [&]<class R, class... Args>(const std::string &name, R (*call)(Args...)) {
    CAPTURE(name);
    if constexpr (std::is_same_v<R, x3d_status>) {
      CHECK(callWithZeros(call) == (accepts.contains(name) ? X3D_OK : X3D_ERR_ARGUMENT));
      CHECK((*x3d_last_error() != 0) == !accepts.contains(name));
    } else {
      callWithZeros(call);
    }
  };
#define X3D_C_CALL(name) check(#name, &name);
#include "c_api_calls.inc"
#undef X3D_C_CALL
}

TEST_CASE("C API no session call with zeroed arguments retires the session") {
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.interaction = X3D_INTERACTION_ALL;
  options.enable_audio = 1;
  for (const bool outputs : {false, true}) {
    Session s(kScene, &options);
    double now = 0;
    forEachSessionCall([&](const std::string &name, auto call) {
      if (name == "x3d_session_destroy") return;
      CAPTURE(name);
      CAPTURE(outputs);
      const x3d_status status = callOn(s.session, outputs, call);
      CAPTURE(x3d_last_error());
      CHECK(status != X3D_ERR_INTERNAL);
      CHECK(x3d_session_tick(s.session, ++now) == X3D_OK);
    });
  }
}

TEST_CASE("C API every call on a failed session says so") {
  Session s(kScene);
  const x3d_node *root = nullptr;
  REQUIRE(x3d_session_find_def(s.session, "Root", &root) == X3D_OK);
  const x3d_field_listener listener = [](void *, const x3d_node *, const char *, const x3d_value *) {
    throw std::runtime_error("listener failure");
  };
  x3d_listener_id id = 0;
  REQUIRE(x3d_session_add_field_listener(s.session, root, "translation", listener, nullptr, &id) == X3D_OK);
  const float translation[] = {1, 2, 3};
  const x3d_value value{X3D_SFVEC3F, 1, translation};
  REQUIRE(x3d_session_set_field(s.session, root, "translation", &value) == X3D_OK);
  REQUIRE(x3d_session_tick(s.session, 1) == X3D_ERR_INTERNAL);
  // These two stay open to a failed session.
  expectEverySessionCall(s.session, X3D_ERR_SESSION_FAILED,
                         {"x3d_session_failure", "x3d_session_x3drc_disconnect"});
}

TEST_CASE("C API every session call from a hook or another thread is refused") {
  struct Host {
    x3d_session *session = nullptr;
    int asked = 0;
  } host;
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.glyph_user = &host;
  options.glyph_handler = [](void *user, const x3d_glyph_request *, x3d_glyph_metrics *) -> x3d_glyph_status {
    auto &h = *static_cast<Host *>(user);
    if (h.session && h.asked++ == 0) {
      // The failure of a session may be read anywhere on its own thread.
      expectEverySessionCall(h.session, X3D_ERR_BUSY, {"x3d_session_failure"});
      CHECK(x3d_session_destroy(h.session) == X3D_ERR_BUSY);
      std::thread([&h] {
        expectEverySessionCall(h.session, X3D_ERR_BUSY);
        CHECK(x3d_session_destroy(h.session) == X3D_ERR_BUSY);
      }).join();
    }
    return X3D_GLYPH_READY;
  };
  Session s(kScene, &options);
  host.session = s.session;
  REQUIRE(x3d_session_invalidate_text(s.session) == X3D_OK);
  s.snapshot();
  CHECK(host.asked > 0);
  CHECK(x3d_session_tick(s.session, 1) == X3D_OK);
}

TEST_CASE("C API session calls from a listener leave the tick in charge") {
  struct Host {
    x3d_session *session = nullptr;
    int heard = 0;
  } host;
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.interaction = X3D_INTERACTION_ALL;
  options.enable_audio = 1;
  Session s(kScene, &options);
  host.session = s.session;
  const x3d_node *root = nullptr;
  REQUIRE(x3d_session_find_def(s.session, "Root", &root) == X3D_OK);
  const x3d_field_listener listener = [](void *user, const x3d_node *, const char *, const x3d_value *) {
    auto &h = *static_cast<Host *>(user);
    ++h.heard;
    forEachSessionCall([&](const std::string &name, auto call) {
      CAPTURE(name);
      const x3d_status status = callOn(h.session, true, call);
      CHECK(status != X3D_ERR_INTERNAL);
      CHECK(status != X3D_ERR_SESSION_FAILED);
    });
    x3d_delta *delta = nullptr;
    CHECK(x3d_session_snapshot(h.session, X3D_VIEW_NONE, &delta) == X3D_ERR_BUSY);
    CHECK(x3d_session_tick(h.session, 5) == X3D_ERR_BUSY);
    CHECK(x3d_session_remove(h.session, nullptr, nullptr, 0) == X3D_ERR_BUSY);
    CHECK(x3d_session_destroy(h.session) == X3D_ERR_BUSY);
  };
  x3d_listener_id id = 0;
  REQUIRE(x3d_session_add_field_listener(s.session, root, "translation", listener, &host, &id) == X3D_OK);
  const float translation[] = {1, 2, 3};
  const x3d_value value{X3D_SFVEC3F, 1, translation};
  REQUIRE(x3d_session_set_field(s.session, root, "translation", &value) == X3D_OK);
  REQUIRE(x3d_session_tick(s.session, 1) == X3D_OK);
  CHECK(host.heard == 1);
  CHECK(x3d_session_tick(s.session, 2) == X3D_OK);
  s.snapshot();
}

TEST_SUITE_END();
