// Manual release benchmark. Correctness checks stay enabled under NDEBUG.
#include "DynamicField.hpp"
#include "QuickJsBackend.hpp"
#include "RuntimeSession.hpp"
#include "SaiContext.hpp"
#include "X3DParse.hpp"
#include "x3d/nodes/Coordinate.hpp"
#include "x3d/nodes/Script.hpp"

#include <any>
#include <chrono>
#include <ctime>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

namespace {
using namespace x3d;
using namespace x3d::runtime;

// One right triangle per three vertices. Only z changes across frames.
enum class Work { Transfer, Allocate, Animate, Rebuild };

std::string program(int n, bool packed, Work work) {
  std::string js = "const n=" + std::to_string(n) + ";";
  const bool fresh = work == Work::Allocate || work == Work::Rebuild;
  if (fresh)
    js += "function prepareEvents(t) {";
  js += packed ? "const a=new Float32Array(3*n);" : "const a=new MFVec3f();";
  js += R"(
    for (let i=0;i<n;++i) {
      const x=2*Math.floor(i/3)+(i%3===1?1:0), y=i%3===2?1:0;
  )";
  js += work == Work::Rebuild ? "const z=t+i%7;" : "const z=0;";
  js +=
      packed ? "a[3*i]=x; a[3*i+1]=y; a[3*i+2]=z;" : "a[i]=new SFVec3f(x,y,z);";
  js += "}";
  if (!fresh)
    js += "function prepareEvents(t) {";
  if (work == Work::Animate) {
    js += packed ? "for (let i=0,j=2;i<n;++i,j+=3) a[j]=t+i%7;"
                 : "for (let i=0;i<n;++i) a[i].z=t+i%7;";
  }
  return js + "points=a; }";
}

void verify(const core::MFVec3f &points, int n, int t) {
  if (points.size() != static_cast<std::size_t>(n))
    throw std::runtime_error("wrong point count");
  for (int i = 0; i < n; ++i) {
    const auto &p = points[i];
    if (p.x != 2 * (i / 3) + (i % 3 == 1) || p.y != (i % 3 == 2) ||
        p.z != (t ? t + i % 7 : 0))
      throw std::runtime_error("wrong point at " + std::to_string(i));
  }
}

template <class Step, class Check>
void measure(const char *kind, int n, bool packed, QuickJsBackend &backend,
             Step step, Check check) {
  constexpr int warmup = 5, frames = 30;
  double cpu = 0, wall = 0;
  for (int t = 1; t <= frames + warmup; ++t) {
    const auto start = std::chrono::steady_clock::now();
    const auto before = std::clock();
    step(t);
    if (t > warmup) {
      cpu += 1000.0 * (std::clock() - before) / CLOCKS_PER_SEC;
      wall += std::chrono::duration<double, std::milli>(
                  std::chrono::steady_clock::now() - start)
                  .count();
    }
    check(t);
  }
  std::cout << kind << ',' << n << ',' << (packed ? "packed" : "ordinary")
            << ',' << cpu / frames << ',' << wall / frames << ','
            << backend.totalMemoryUsed() << ',' << n * sizeof(core::SFVec3f)
            << std::endl;
}

void transfer(int n, bool packed, Work work) {
  nodes::Script script;
  X3DExecutionContext ctx;
  SaiContext sai(ctx, script, "bench", "1");
  auto backend = std::make_shared<QuickJsBackend>();
  ctx.authorFields().addAuthorField(
      script, AuthorFieldDecl{"points",
                              core::X3DFieldType::MFVec3f,
                              core::AccessType::OutputOnly,
                              {}});
  int writes = 0;
  ctx.addNodeFieldWriteListener(&script, [&](const auto &) { ++writes; });
  const auto handle = backend->load(script, program(n, packed, work), sai);
  if (!handle)
    throw std::runtime_error("load failed");
  backend->initialize(handle);
  measure(
      work == Work::Allocate ? "allocate" : "transfer", n, packed, *backend,
      [&](int t) {
        backend->prepareEvents(handle, t);
        ctx.process();
      },
      [&](int t) {
        if (writes != t)
          throw std::runtime_error("missing same-value assignment");
        const auto value = ctx.authorFields().getValue(script, "points");
        verify(std::any_cast<const core::MFVec3f &>(value), n, 0);
      });
  backend->shutdown(handle);
  ctx.authorFields().erase(script);
}

void scene(int n, bool packed, Work work) {
  const std::string xml = R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape><TriangleSet><Coordinate DEF="C"/></TriangleSet></Shape>
    <Script DEF="S"><field name="points" type="MFVec3f" accessType="outputOnly"/>
    <![CDATA[
  )" + program(n, packed, work) +
                          R"(]]></Script>
    <ROUTE fromNode="S" fromField="points" toNode="C" toField="set_point"/>
    </Scene></X3D>)";
  SessionOptions options;
  auto backend = std::make_shared<QuickJsBackend>();
  options.scripts.engines.push_back(backend);
  auto session = RuntimeSession::create(codec::parseDocument(xml), options);
  const auto *coord =
      dynamic_cast<nodes::Coordinate *>(session->scene().resolve("C").get());
  if (!coord)
    throw std::runtime_error("missing Coordinate");
  session->tick(0);
  const auto snapshot = session->fullSnapshot();
  if (snapshot.added.size() != 1)
    throw std::runtime_error("missing mesh");
  const auto id = snapshot.added.front();
  measure(
      work == Work::Animate ? "scene" : "rebuild", n, packed, *backend,
      [&](int t) {
        session->tick(t);
        const auto delta = session->delta();
        if (delta.updatedGeometry.size() != 1 ||
            delta.updatedGeometry.front() != id)
          throw std::runtime_error("missing geometry delta");
      },
      [&](int t) {
        verify(coord->getPoint(), n, t);
        verify(session->extractor().item(id).mesh->positions, n, t);
      });
}
} // namespace

int main() {
  std::cout << "case,vertices,mode,cpu_ms,wall_ms,live_js_bytes,native_payload_"
               "bytes\n";
  for (int n : {1023, 12288, 49152}) {
    for (auto work : {Work::Transfer, Work::Allocate})
      for (bool packed : {false, true})
        transfer(n, packed, work);
    for (auto work : {Work::Animate, Work::Rebuild})
      for (bool packed : {false, true})
        scene(n, packed, work);
  }
}
