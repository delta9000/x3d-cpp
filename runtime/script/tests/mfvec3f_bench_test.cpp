// Linked only against the benchmark's private QuickJS backend.
#include "QuickJsBackend.hpp"
#include "ScriptBackendTestCases.hpp"

#include <cmath>
#include <limits>

using namespace script_backend_tests;
using x3d::runtime::QuickJsBackend;

TEST_CASE(
    "QuickJS packed MFVec3f follows ordinary assignment and mutation order") {
  for (bool packed : {false, true}) {
    CAPTURE(packed);
    Fixture fix;
    QuickJsBackend backend;
    auto &store = fix.ctx.authorFields();
    store.addAuthorField(
        fix.script, {"out", X3DFieldType::MFVec3f, AccessType::OutputOnly, {}});
    store.addAuthorField(
        fix.script,
        {"mark", X3DFieldType::SFInt32, AccessType::OutputOnly, {}});
    store.addAuthorField(fix.script,
                         {"held", X3DFieldType::MFVec3f,
                          AccessType::InputOutput, MFVec3f{{1, 2, 3}}});
    std::string order;
    fix.ctx.addNodeFieldWriteListener(
        &fix.script, [&](const auto &event) { order += event.field; });
    const std::string source =
        std::string("const packed=") + (packed ? "true;" : "false;") + R"(
      const a = packed ? new Float32Array([99,1,2,3,88]).subarray(1,4)
                       : new MFVec3f(new SFVec3f(1,2,3));
      function step(i) {
        if (i === 1) { mark = i; out = a; }
        if (i === 2) { out = a; mark = i; held = held; }
        if (i === 3) {
          if (packed) a[1] = -0.25; else a[0].y = -0.25;
          held[0].x = 9; mark = i;
        }
        if (i === 5) { out = packed ? new Float32Array(0) : new MFVec3f(); }
        if (i === 6) { out = new MFVec3f(new SFVec3f(4,5,6)); }
        if (i === 7) {
          out = packed ? new Float32Array(2) : {get length() {throw Error('invalid')}};
          mark = i;
        }
        if (i === 8) { out = a; }
      }
    )";
    const auto h = loadSource(backend, fix, source);
    REQUIRE(h != kInvalidScriptHandle);
    backend.initialize(h);
    auto step = [&](int i, const char *expected, const MFVec3f &points) {
      order.clear();
      backend.invoke(h, "step", SFInt32(i), X3DFieldType::SFInt32, i);
      fix.ctx.process();
      CHECK(order == expected);
      CHECK(std::any_cast<MFVec3f>(store.getValue(fix.script, "out")) ==
            points);
    };
    step(1, "markout", {{1, 2, 3}});
    step(2, "outmark", {{1, 2, 3}});
    const auto snapshot = store.getValue(fix.script, "out");
    step(3, "markoutheld", {{1, -0.25f, 3}});
    CHECK(std::any_cast<MFVec3f>(snapshot) == MFVec3f{{1, 2, 3}});
    CHECK(std::any_cast<MFVec3f>(store.getValue(fix.script, "held")) ==
          MFVec3f{{9, 2, 3}});
    step(4, "", {{1, -0.25f, 3}});
    step(5, "out", {});
    step(6, "out", {{4, 5, 6}});
    step(7, "mark", {{4, 5, 6}});
    step(8, "out", {{1, -0.25f, 3}});
    backend.shutdown(h);
    store.erase(fix.script);
  }
}

TEST_CASE(
    "QuickJS packed MFVec3f rejects invalid views without partial output") {
  Fixture fix;
  QuickJsBackend backend;
  auto &store = fix.ctx.authorFields();
  store.addAuthorField(
      fix.script, {"out", X3DFieldType::MFVec3f, AccessType::OutputOnly, {}});
  store.addAuthorField(
      fix.script, {"mark", X3DFieldType::SFInt32, AccessType::OutputOnly, {}});
  std::string order;
  fix.ctx.addNodeFieldWriteListener(
      &fix.script, [&](const auto &event) { order += event.field; });
  const auto h = loadSource(backend, fix, R"(
    const good = new Float32Array([1,2,3]);
    Object.defineProperty(good, 'length', {get(){throw Error('shadowed')}});
    function initialize() { out = good; }
    function step(i) {
      switch(i) {
        case 1: out = new Float32Array(4); break;
        case 2: out = new Float64Array(3); break;
        case 3: out = new ArrayBuffer(12); break;
        case 4: out = new DataView(new ArrayBuffer(12)); break;
        case 5: out = new SharedArrayBuffer(12); break;
        case 6: out = new Float32Array(new SharedArrayBuffer(12)); break;
        case 7: out = new Float32Array(new ArrayBuffer(12,{maxByteLength:24})); break;
        case 8: out = new Float32Array(3); out.buffer.transfer(); break;
        case 9: out = new Float32Array([1,2,3,4,5,NaN]); break;
        case 10: out = new Float32Array([Infinity,2,3]); break;
        case 11: out = new Float32Array(3*((1<<22)+1)); break;
        case 12: out = good; break;
        case 13: out = new Float32Array([-0, 1/3, 3.4028234663852886e38]); break;
      }
      mark = i;
    }
  )");
  REQUIRE(h != kInvalidScriptHandle);
  backend.initialize(h);
  fix.ctx.process();
  REQUIRE(order == "out");
  for (int i = 1; i <= 12; ++i) {
    CAPTURE(i);
    order.clear();
    backend.invoke(h, "step", SFInt32(i), X3DFieldType::SFInt32, i);
    fix.ctx.process();
    CHECK(order == (i == 12 ? "outmark" : "mark"));
    CHECK(std::any_cast<MFVec3f>(store.getValue(fix.script, "out")) ==
          MFVec3f{{1, 2, 3}});
  }
  backend.invoke(h, "step", SFInt32(13), X3DFieldType::SFInt32, 13);
  fix.ctx.process();
  const auto points = std::any_cast<MFVec3f>(store.getValue(fix.script, "out"));
  REQUIRE(points.size() == 1);
  CHECK(std::signbit(points[0].x));
  CHECK(points[0].y == 1.0f / 3);
  CHECK(points[0].z == std::numeric_limits<float>::max());
  backend.shutdown(h);
  store.erase(fix.script);
}
