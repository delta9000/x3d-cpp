#include "c_api_test.h"

#include "doctest/doctest.h"
#include "x3d/x3d_c.h"

#include <cstring>
#include <stdexcept>
#include <string>
#include <thread>

TEST_CASE("C API loads, validates and converts documents") {
  CHECK(x3d_c_test_document() == 0);
}
TEST_CASE("C API reads and queues each SF and MF value representation") {
  CHECK(x3d_c_test_values() == 0);
}
TEST_CASE("C API reentrant listeners, routed input and render deltas") {
  CHECK(x3d_c_test_runtime() == 0);
}
TEST_CASE("C API rejects foreign and detached node bindings") {
  CHECK(x3d_c_test_retirement() == 0);
}

TEST_CASE("C API enforces session thread affinity and isolates last-error strings") {
  const char xml[] = "<X3D><Scene><Transform DEF='Root'/></Scene></X3D>";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, &session) == X3D_OK);
  const x3d_node *node = nullptr;
  REQUIRE(x3d_session_find_def(session, "Missing", &node) == X3D_ERR_NOT_FOUND);
  const std::string mainError = x3d_last_error();
  x3d_status wrongThreadTick = X3D_OK;
  x3d_status wrongThreadDestroy = X3D_OK;
  std::string initialError, workerError;
  std::thread worker([&] {
    initialError = x3d_last_error();
    wrongThreadTick = x3d_session_tick(session, 0);
    wrongThreadDestroy = x3d_session_destroy(session);
    workerError = x3d_last_error();
  });
  worker.join();
  CHECK(initialError.empty());
  CHECK(wrongThreadTick == X3D_ERR_THREAD);
  CHECK(wrongThreadDestroy == X3D_ERR_THREAD);
  CHECK_FALSE(workerError.empty());
  CHECK(workerError != mainError);
  CHECK(mainError == x3d_last_error());
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API contains native exceptions and retires a partially advanced session") {
  const char xml[] = "<X3D><Scene><Transform DEF='Root'/></Scene></X3D>";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, &session) == X3D_OK);
  const x3d_node *node = nullptr;
  REQUIRE(x3d_session_find_def(session, "Root", &node) == X3D_OK);
  x3d_listener_id id = 0;
  x3d_field_listener listener = [](void *, const x3d_node *, const char *, const x3d_value *) {
    throw std::runtime_error("test callback failure");
  };
  REQUIRE(x3d_session_add_field_listener(session, node, "translation", listener, nullptr, &id) ==
          X3D_OK);
  const float translation[] = {1, 2, 3};
  const x3d_value value{X3D_SFVEC3F, 1, translation};
  REQUIRE(x3d_session_set_field(session, node, "translation", &value) == X3D_OK);
  CHECK(x3d_session_tick(session, 0) == X3D_ERR_INTERNAL);
  CHECK(std::strcmp(x3d_last_error(), "test callback failure") == 0);
  CHECK(x3d_session_tick(session, 1) == X3D_ERR_SESSION_FAILED);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}
