// QuickJS-ng ScriptEngine implementation; see ADR-0022.
// Engine types and headers stay private to this translation unit.
//
// JS_Eval, JS_Get*, JS_Call, and JS_New* return owned JSValues. JsValue frees
// those references on scope exit; freeing special tags is a documented no-op.
// JS_SetPropertyStr and JS_SetPropertyUint32 consume their value reference:
// do not also wrap that reference in JsValue.
// JS_NewString copies its input, so source storage must survive until it returns.
#include "QuickJsBackend.hpp"

#include "DeterministicDate.hpp" // Date.now()/new Date() -> injected clock
#include "BrowserServices.hpp"   // Browser services shared with Duktape
#include "FieldWriteOrder.hpp" // outputs leave in the order the script wrote them
#include "FieldTypesPrelude.hpp" // SF*/MF* constructors and prototypes
#include "ProtoNameMaps.hpp"     // field type names for MF element defaults
#include "DynamicField.hpp" // author-field store
#include "SaiContext.hpp"   // post author outputs into the cascade
#include "x3d/nodes/X3DNode.hpp"      // SFNode wrapping (X3DNode*)
#include "x3d/core/X3Dtypes.hpp"     // SF*/MF* concrete C++ types

#include "quickjs.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <new>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__APPLE__) || defined(__linux__)
#include <pthread.h>
#endif

#if defined(__APPLE__)
#include <malloc/malloc.h>
#elif defined(__linux__) || defined(__EMSCRIPTEN__) || defined(_WIN32)
#include <malloc.h>
#endif

namespace x3d::runtime {

using namespace x3d::core;

namespace {

// Bytes of the calling thread's stack below this frame, or 0 where the
// platform does not say.
std::size_t stackBytesLeft() {
  char probe = 0;
  const auto sp = reinterpret_cast<std::uintptr_t>(&probe);
  std::uintptr_t low = 0;
#if defined(_WIN32)
  ULONG_PTR lo = 0, hi = 0;
  GetCurrentThreadStackLimits(&lo, &hi);
  low = lo;
#elif defined(__APPLE__)
  const pthread_t self = pthread_self();
  low = reinterpret_cast<std::uintptr_t>(pthread_get_stackaddr_np(self)) -
        pthread_get_stacksize_np(self);
#elif defined(__linux__)
  pthread_attr_t attr;
  if (pthread_getattr_np(pthread_self(), &attr) != 0) return 0;
  void *addr = nullptr;
  std::size_t size = 0;
  if (pthread_attr_getstack(&attr, &addr, &size) == 0)
    low = reinterpret_cast<std::uintptr_t>(addr);
  pthread_attr_destroy(&attr);
#endif
  return low != 0 && sp > low ? sp - low : 0;
}

// QuickJS stops runaway recursion at its stack limit (1 MiB by default),
// counted from the thread's stack top at entry. A thread with a smaller
// stack (512 KiB for secondary threads on macOS) would overflow first, so
// the limit is cut to what the thread has, keeping a quarter (at least
// 64 KiB) for the native frames that run under script calls.
void fitStackLimit(JSRuntime *rt) {
  const std::size_t left = stackBytesLeft();
  if (left == 0) return;
  const std::size_t reserve = std::max<std::size_t>(left / 4, 64 * 1024);
  const std::size_t fit = left > reserve ? left - reserve : left / 2;
  JS_SetMaxStackSize(rt, std::min<std::size_t>(JS_DEFAULT_STACK_SIZE, fit));
}

// RAII guard for an owned JSValue. Frees on scope exit against the context it
// was created in. Move-only (transfers ownership).

class JsValue {
public:
  JsValue(JSContext *ctx, JSValue v) : ctx_(ctx), v_(v) {}
  ~JsValue() {
    if (ctx_) JS_FreeValue(ctx_, v_);
  }
  JsValue(JsValue &&o) noexcept : ctx_(o.ctx_), v_(o.v_) {
    o.ctx_ = nullptr;
    o.v_ = JS_UNDEFINED;
  }
  JsValue &operator=(JsValue &&o) noexcept {
    if (this != &o) {
      if (ctx_) JS_FreeValue(ctx_, v_);
      ctx_ = o.ctx_;
      v_ = o.v_;
      o.ctx_ = nullptr;
      o.v_ = JS_UNDEFINED;
    }
    return *this;
  }
  JsValue(const JsValue &) = delete;
  JsValue &operator=(const JsValue &) = delete;

  const JSValue &get() const { return v_; }
  bool isException() const { return JS_IsException(v_); }
  bool isUndefined() const { return JS_IsUndefined(v_); }

private:
  JSContext *ctx_ = nullptr;
  JSValue v_ = JS_UNDEFINED;
};

SaiContext *saiOf(JSContext *ctx);

// Drain a pending QuickJS exception (clears it) into the script's SaiContext
// log (print output, capped at its logBytes). Used after any JS_Eval / JS_Call
// that returned JS_EXCEPTION so the context stays clean.
void logException(JSContext *ctx, const char *where) {
  JsValue exc(ctx, JS_GetException(ctx));
  const char *str = JS_ToCString(ctx, exc.get());
  if (SaiContext *sai = saiOf(ctx))
    sai->printError(std::string(where) + " error: " + (str ? str : "<unprintable>") + "\n");
  if (str) JS_FreeCString(ctx, str);
}

// Scalar reader helpers (the JS_To* family returns -1 on a failed coercion;
// we treat that as the zero value, matching Duktape's lenient duk_to_*).

double toNumber(JSContext *ctx, JSValueConst v) {
  double d = 0.0;
  JS_ToFloat64(ctx, &d, v);  // leaves d untouched (0) on error
  return d;
}
int32_t toInt32(JSContext *ctx, JSValueConst v) {
  int32_t i = 0;
  JS_ToInt32(ctx, &i, v);
  return i;
}
bool toBool(JSContext *ctx, JSValueConst v) {
  int b = JS_ToBool(ctx, v);
  return b > 0;
}
SFString toStdString(JSContext *ctx, JSValueConst v) {
  size_t len = 0;
  const char *s = JS_ToCStringLen(ctx, &len, v);
  if (!s) return SFString{};
  SFString out(s, len);
  JS_FreeCString(ctx, s);
  return out;
}

// Read a named numeric property off a JS object (owned ref freed here).
double getNumberProp(JSContext *ctx, JSValueConst obj, const char *name) {
  JsValue p(ctx, JS_GetPropertyStr(ctx, obj, name));
  return toNumber(ctx, p.get());
}

// SFNode <-> JS opaque handle. A non-null node becomes an instance of the
// native X3DNode class whose opaque slot carries its NodeHandleTable id; a null
// node becomes JS null. The opaque slot is invisible to script code and
// JS_GetOpaque checks the class, so a script can neither read nor forge a
// handle. The id resolves through this script's table to the node's owning
// shared_ptr (null once the node is gone) — see NodeHandleTable.hpp.

// The named components of the tuple field types.
enum Component : std::uint8_t { X, Y, Z, W, R, G, B, A, Angle };
constexpr std::array<const char *, 9> kComponentNames{"x", "y", "z", "w", "r", "g", "b", "a", "angle"};

struct Tuple {
  const char *type;
  std::size_t size;
  std::array<Component, 4> parts;
};
enum TupleId : std::uint8_t {
  Vec2f, Vec2d, Vec3f, Vec3d, Vec4f, Vec4d, Quaternion, Color, ColorRGBA, Rotation
};
constexpr std::array<Tuple, 10> kTuples{{{"SFVec2f", 2, {X, Y}},
                                         {"SFVec2d", 2, {X, Y}},
                                         {"SFVec3f", 3, {X, Y, Z}},
                                         {"SFVec3d", 3, {X, Y, Z}},
                                         {"SFVec4f", 4, {X, Y, Z, W}},
                                         {"SFVec4d", 4, {X, Y, Z, W}},
                                         {"SFQuaternion", 4, {X, Y, Z, W}},
                                         {"SFColor", 3, {R, G, B}},
                                         {"SFColorRGBA", 4, {R, G, B, A}},
                                         {"SFRotation", 4, {X, Y, Z, Angle}}}};

// One JSContext backs exactly one loaded script, so the SaiContext is threaded
// to every native callback via JS_SetContextOpaque(ctx, sai) (the QuickJS
// analogue of Duktape's per-function \xff sai stamp, but simpler because the
// context is 1:1 with the script).
// The context opaque: the script's SaiContext plus the native tables the
// backend reads (field-type prototypes, output field slots). Kept in C++ rather
// than on hidden globals so script code can neither reach nor replace them.
// The values are owned and freed with the context (Impl::freeEntry).
struct CtxState {
  SaiContext *sai = nullptr;
  JSValue protos = JS_UNDEFINED;  // field-type name -> prototype
#ifdef X3D_MFVEC3F_BENCH
  JSClassID sharedBuffer = 0;
  JSValue resizable = JS_UNDEFINED; // original ArrayBuffer.prototype.resizable getter
#endif
  JSValue slots = JS_UNDEFINED;   // output field name -> {v, assigned}
  FieldWriteOrder writes;         // the output fields this callback assigned
  JSValue nodeMethods = JS_UNDEFINED; // browser::kNodeMethodsName
  std::array<JSAtom, kComponentNames.size()> components{};
  JSValue objectProto = JS_UNDEFINED;
  // Per tuple type: its prototype, and an object with none, the first, the
  // first two ... of its components. Those keep the engine's object layouts
  // alive, so each element of an MF value reuses them.
  struct Layout {
    JSValue proto = JS_UNDEFINED;
    std::array<JSValue, 4> anchors{JS_UNDEFINED, JS_UNDEFINED, JS_UNDEFINED, JS_UNDEFINED};
    void free(JSContext *ctx) {
      JS_FreeValue(ctx, std::exchange(proto, JS_UNDEFINED));
      for (auto &anchor : anchors) JS_FreeValue(ctx, std::exchange(anchor, JS_UNDEFINED));
    }
  };
  std::array<Layout, kTuples.size()> layouts;
};

CtxState *stateOf(JSContext *ctx) {
  return static_cast<CtxState *>(JS_GetContextOpaque(ctx));
}

SaiContext *saiOf(JSContext *ctx) {
  CtxState *state = stateOf(ctx);
  return state ? state->sai : nullptr;
}

// The native X3DNode class of one runtime, and the live object of each node
// handle. Two references to one node are the same object, so `==` compares
// nodes. The table does not keep an object alive; its finalizer removes it.
// Kept in the runtime opaque.
struct NodeClass {
  JSClassID id = 0;
  std::unordered_map<NodeHandleTable::Id, JSValue> objects;
};

NodeClass &nodeClassOf(JSRuntime *rt) {
  return *static_cast<NodeClass *>(JS_GetRuntimeOpaque(rt));
}

NodeHandleTable::Id nodeIdOf(JSRuntime *rt, JSValueConst v) {
  return static_cast<NodeHandleTable::Id>(
      reinterpret_cast<uintptr_t>(JS_GetOpaque(v, nodeClassOf(rt).id)));
}

void finalizeNode(JSRuntime *rt, JSValueConst v) {
  nodeClassOf(rt).objects.erase(nodeIdOf(rt, v));
}

JSValue pushNode(JSContext *ctx, const SFNode &node) {
  SaiContext *sai = saiOf(ctx);
  if (!node || !sai || !sai->active()) return JS_NULL;
  NodeClass &nodes = nodeClassOf(JS_GetRuntime(ctx));
  const NodeHandleTable::Id id = sai->nodeHandles().intern(node);
  if (const auto it = nodes.objects.find(id); it != nodes.objects.end())
    return JS_DupValue(ctx, it->second);
  // May collect garbage, which finalizes other node objects.
  JSValue obj = JS_NewObjectClass(ctx, nodes.id);
  if (JS_IsException(obj)) return obj;
  try {
    nodes.objects.emplace(id, obj);
  } catch (...) {
    JS_FreeValue(ctx, obj); // its opaque is unset: the finalizer finds no entry
    throw;
  }
  JS_SetOpaque(obj, reinterpret_cast<void *>(static_cast<uintptr_t>(id)));
  return obj;
}

SFNode extractNode(JSContext *ctx, JSValueConst v) {
  SaiContext *sai = saiOf(ctx);
  if (!sai || !sai->active()) return nullptr;
  return sai->nodeHandles().resolve(nodeIdOf(JS_GetRuntime(ctx), v));
}

// Structured-SF pushers — each returns a fresh owned JS object whose named
// numeric fields mirror the Duktape shape exactly (SFVec3f -> {x,y,z};
// SFColor -> {r,g,b}; SFRotation -> {x,y,z,angle}; etc).

void setNum(JSContext *ctx, JSValue obj, const char *name, double v) {
  JS_SetPropertyStr(ctx, obj, name, JS_NewFloat64(ctx, v));  // consumes ref
}

// Output field accessor halves. func_data[0] is the field's {v, assigned}
// record, and func_data[1] its place in the script's field list.
JSValue outputFieldGet(JSContext *ctx, JSValueConst, int, JSValueConst *, int,
                       JSValueConst *data) {
  return JS_GetPropertyStr(ctx, data[0], "v");
}

JSValue outputFieldSet(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv,
                       int, JSValueConst *data) {
  JS_SetPropertyStr(ctx, data[0], "v",
                    argc > 0 ? JS_DupValue(ctx, argv[0]) : JS_UNDEFINED);
  JS_SetPropertyStr(ctx, data[0], "assigned", JS_TRUE);
  stateOf(ctx)->writes.wrote(static_cast<std::size_t>(JS_VALUE_GET_INT(data[1])));
  return JS_UNDEFINED;
}

// Give `o` the prototype of field type `type` (methods and index accessors)
// and return it. A no-op when the prelude is not installed. The type's first
// use builds the prototype in script, which can fail (JS_EXCEPTION).
JSValue adopt(JSContext *c, JSValue o, const char *type) {
  if (!JS_IsObject(o)) return o;
  const CtxState *state = stateOf(c);
  if (state && JS_IsObject(state->protos)) {
    JSValue proto = JS_GetPropertyStr(c, state->protos, type);
    if (JS_IsException(proto)) {
      JS_FreeValue(c, o);
      return proto;
    }
    if (JS_IsObject(proto)) JS_SetPrototype(c, o, proto);
    JS_FreeValue(c, proto);
  }
  return o;
}

// Fill in the layout of tuple type `id` at its first use. False with an
// exception pending on failure; the next use tries again.
bool makeLayout(JSContext *c, std::size_t id) {
  CtxState &state = *stateOf(c);
  const Tuple &tuple = kTuples[id];
  JsValue proto(c, JS_GetPropertyStr(c, state.protos, tuple.type));
  if (proto.isException()) return false;
  CtxState::Layout made;
  made.proto = JS_DupValue(c, proto.get());
  bool ok = true;
  for (std::size_t i = 0; ok && i < tuple.size; ++i) {
    made.anchors[i] = JS_NewObjectProto(c, made.proto);
    ok = !JS_IsException(made.anchors[i]);
    for (std::size_t part = 0; ok && part < i; ++part)
      ok = JS_DefinePropertyValue(c, made.anchors[i], state.components[tuple.parts[part]],
                                  JS_NewInt32(c, 0), JS_PROP_C_W_E) >= 0;
  }
  if (ok) std::swap(state.layouts[id], made);
  made.free(c);
  return ok;
}

// A tuple value: an object with the type's prototype and one number per
// component.
template <TupleId Id>
JSValue pushTuple(JSContext *c, const std::array<double, kTuples[Id].size> &values) {
  constexpr const Tuple &tuple = kTuples[Id];
  const CtxState &state = *stateOf(c);
  if (JS_IsUndefined(state.layouts[Id].proto) && JS_IsObject(state.protos) && !makeLayout(c, Id))
    return JS_EXCEPTION;
  const JSValue proto = state.layouts[Id].proto;
  const auto name = [&](std::size_t i) { return state.components[tuple.parts[i]]; };
  // Component writes can invoke setters on Object.prototype before adoption.
  // An array index setter can install one between elements.
  bool direct = JS_IsObject(proto);
  for (std::size_t i = 0; direct && i < values.size(); ++i)
    direct = !JS_HasProperty(c, state.objectProto, name(i));
  JSValue o = direct ? JS_NewObjectProto(c, proto) : JS_NewObject(c);
  if (JS_IsException(o)) return o;
  for (std::size_t i = 0; i < values.size(); ++i) {
    const JSValue v = JS_NewFloat64(c, values[i]);
    if (!direct) {
      JS_SetProperty(c, o, name(i), v);
    } else if (JS_DefinePropertyValue(c, o, name(i), v, JS_PROP_C_W_E) < 0) {
      JS_FreeValue(c, o);
      return JS_EXCEPTION;
    }
  }
  if (!direct && JS_IsObject(proto)) JS_SetPrototype(c, o, proto);
  return o;
}

JSValue pushSFVec2f(JSContext *c, const SFVec2f &v) { return pushTuple<Vec2f>(c, {v.x, v.y}); }
JSValue pushSFVec2d(JSContext *c, const SFVec2d &v) { return pushTuple<Vec2d>(c, {v.x, v.y}); }
JSValue pushSFVec3f(JSContext *c, const SFVec3f &v) { return pushTuple<Vec3f>(c, {v.x, v.y, v.z}); }
JSValue pushSFVec3d(JSContext *c, const SFVec3d &v) { return pushTuple<Vec3d>(c, {v.x, v.y, v.z}); }
JSValue pushSFVec4f(JSContext *c, const SFVec4f &v) {
  return pushTuple<Vec4f>(c, {v.x, v.y, v.z, v.w});
}
JSValue pushSFVec4d(JSContext *c, const SFVec4d &v) {
  return pushTuple<Vec4d>(c, {v.x, v.y, v.z, v.w});
}
JSValue pushSFQuaternion(JSContext *c, const SFQuaternion &v) {
  return pushTuple<Quaternion>(c, {v.x, v.y, v.z, v.w});
}
JSValue pushSFColor(JSContext *c, const SFColor &v) { return pushTuple<Color>(c, {v.r, v.g, v.b}); }
JSValue pushSFColorRGBA(JSContext *c, const SFColorRGBA &v) {
  return pushTuple<ColorRGBA>(c, {v.r, v.g, v.b, v.a});
}
JSValue pushSFRotation(JSContext *c, const SFRotation &v) {
  return pushTuple<Rotation>(c, {v.x, v.y, v.z, v.angle});
}

// Structured-SF poppers — read named numeric fields back off a JS object.

double component(JSContext *c, JSValueConst obj, Component which) {
  JsValue p(c, JS_GetProperty(c, obj, stateOf(c)->components[which]));
  return toNumber(c, p.get());
}

SFVec2f toSFVec2f(JSContext *c, JSValueConst i) {
  return {(float)component(c, i, X), (float)component(c, i, Y)};
}
SFVec2d toSFVec2d(JSContext *c, JSValueConst i) {
  return {component(c, i, X), component(c, i, Y)};
}
SFVec3f toSFVec3f(JSContext *c, JSValueConst i) {
  return {(float)component(c, i, X), (float)component(c, i, Y),
          (float)component(c, i, Z)};
}
SFVec3d toSFVec3d(JSContext *c, JSValueConst i) {
  return {component(c, i, X), component(c, i, Y),
          component(c, i, Z)};
}
SFVec4f toSFVec4f(JSContext *c, JSValueConst i) {
  return {(float)component(c, i, X), (float)component(c, i, Y),
          (float)component(c, i, Z), (float)component(c, i, W)};
}
SFVec4d toSFVec4d(JSContext *c, JSValueConst i) {
  return {component(c, i, X), component(c, i, Y),
          component(c, i, Z), component(c, i, W)};
}
SFQuaternion toSFQuaternion(JSContext *c, JSValueConst i) {
  return {component(c, i, X), component(c, i, Y),
          component(c, i, Z), component(c, i, W)};
}
SFColor toSFColor(JSContext *c, JSValueConst i) {
  return {(float)component(c, i, R), (float)component(c, i, G),
          (float)component(c, i, B)};
}
SFColorRGBA toSFColorRGBA(JSContext *c, JSValueConst i) {
  return {(float)component(c, i, R), (float)component(c, i, G),
          (float)component(c, i, B), (float)component(c, i, A)};
}
SFRotation toSFRotation(JSContext *c, JSValueConst i) {
  return {(float)component(c, i, X), (float)component(c, i, Y),
          (float)component(c, i, Z), (float)component(c, i, Angle)};
}

// Generic MF push/pop via element functors. JS_NewArray + JS_SetPropertyUint32
// (which consumes the element ref) for push; length + JS_GetPropertyUint32
// (owned ref, freed per element) for pop.

template <typename Vec, typename PushElem>
JSValue pushMF(JSContext *c, const char *type, const Vec &v, PushElem pushElem) {
  JSValue arr = JS_NewArray(c);
  if (JS_IsException(arr)) return arr;
  for (std::size_t i = 0; i < v.size(); ++i) {
    JSValue elem = pushElem(c, v[i]);          // owned
    if (JS_IsException(elem)) {
      JS_FreeValue(c, arr);
      return elem;
    }
    // Consumes elem. Unlike the Uint32 form, polls the call deadline.
    if (JS_SetPropertyInt64(c, arr, static_cast<int64_t>(i), elem) < 0) {
      JS_FreeValue(c, arr);
      return JS_EXCEPTION;
    }
  }
  return adopt(c, arr, type);
}

template <typename Vec, typename ToElem>
Vec toMF(JSContext *c, JSValueConst arr, X3DFieldType type, ToElem toElem) {
  Vec out;
  if (!JS_IsObject(arr)) return out;
  uint32_t n = 0;
  {
    JsValue len(c, JS_GetPropertyStr(c, arr, "length"));
    JS_ToUint32(c, &n, len.get());
  }
  if (n > ScriptEngine::kMaxMFLength) {
    JS_ThrowRangeError(c, "MF value has %u elements; the limit is %u", n,
                       ScriptEngine::kMaxMFLength);
    return out;
  }
  out.reserve(n);
  for (uint32_t i = 0; i < n; ++i) {
    JsValue elem(c, JS_GetPropertyUint32(c, arr, i));
    if (elem.isException()) break;
    if (elem.isUndefined()) {  // `length` grew past the assigned elements
      out.push_back(mfElementDefault<typename Vec::value_type>(type));
      continue;
    }
    out.push_back(toElem(c, elem.get()));
    // A getter or Proxy trap threw (or the call budget interrupted it): stop
    // converting; the caller sees the pending exception.
    if (JS_HasException(c)) break;
  }
  return out;
}

#ifdef X3D_MFVEC3F_BENCH
#include "tests/PackedOutput.inc"
#endif

// SFMatrix <-> JS: a flat row-major array of N*N numbers, with the prototype of
// field type `type`.
template <typename M, int N> JSValue pushSFMatrix(JSContext *c, const M &m, const char *type) {
  JSValue arr = JS_NewArray(c);
  if (JS_IsException(arr)) return arr;
  uint32_t k = 0;
  for (int r = 0; r < N; ++r)
    for (int col = 0; col < N; ++col)
      JS_SetPropertyUint32(c, arr, k++,
                           JS_NewFloat64(c, static_cast<double>(m.matrix[r][col])));
  return adopt(c, arr, type);
}
template <typename M, int N, typename T>
M toSFMatrix(JSContext *c, JSValueConst arr) {
  M m{};
  if (!JS_IsObject(arr)) return m;
  uint32_t k = 0;
  for (int r = 0; r < N; ++r)
    for (int col = 0; col < N; ++col) {
      JsValue cell(c, JS_GetPropertyUint32(c, arr, k++));
      m.matrix[r][col] = static_cast<T>(toNumber(c, cell.get()));
    }
  return m;
}

// SFImage <-> JS (ISO 19777-1 ECMAScript binding): an object with x, y, comp,
// and array (MFInt32 of packed pixels, high-byte-first — same packing as the
// wire form). Each pixel packs numComponents bytes into one unsigned integer.
JSValue pushSFImage(JSContext *c, const SFImage &img) {
  JSValue obj = JS_NewObject(c);
  if (JS_IsException(obj)) return obj;
  setNum(c, obj, "x", img.width);
  setNum(c, obj, "y", img.height);
  setNum(c, obj, "comp", img.numComponents);
  JSValue arr = JS_NewArray(c);
  const int nc = img.numComponents;
  const std::size_t pixels =
      (nc > 0) ? (img.data.size() / static_cast<std::size_t>(nc)) : 0;
  for (std::size_t p = 0; p < pixels; ++p) {
    unsigned long packed = 0;
    for (int b = 0; b < nc; ++b)
      packed = (packed << 8) |
               static_cast<unsigned long>(img.data[p * nc + b]);
    JS_SetPropertyUint32(c, arr, (uint32_t)p,
                         JS_NewFloat64(c, static_cast<double>(packed)));
  }
  JS_SetPropertyStr(c, obj, "array", arr);  // consumes arr
  return adopt(c, obj, "SFImage");
}
// `pixelBudget` is the pixels still allowed in this conversion: kMaxMFLength
// for one SFImage, shared by every image of an MFImage so the native copy stays
// bounded however the script splits it.
SFImage toSFImage(JSContext *c, JSValueConst obj, std::size_t &pixelBudget) {
  SFImage img{0, 0, 0, {}};
  if (!JS_IsObject(obj)) return img;
  // Script values are untrusted: a negative, NaN or huge dimension would wrap
  // the unsigned pixel count, and comp outside [0,4] would over-shift.
  const auto dim = [](double v) { return v > 0 && v < 2147483647.0 ? static_cast<int>(v) : 0; };
  img.width = dim(getNumberProp(c, obj, "x"));
  img.height = dim(getNumberProp(c, obj, "y"));
  img.numComponents = std::min(dim(getNumberProp(c, obj, "comp")), 4);
  const int nc = img.numComponents;
  const std::size_t pixels = static_cast<std::size_t>(img.width) *
                             static_cast<std::size_t>(img.height);
  JsValue arr(c, JS_GetPropertyStr(c, obj, "array"));
  if (JS_IsObject(arr.get())) {
    uint32_t n = 0;
    {
      JsValue len(c, JS_GetPropertyStr(c, arr.get(), "length"));
      JS_ToUint32(c, &n, len.get());
    }
    const std::size_t count = std::min<std::size_t>(n, pixels);
    if (count > pixelBudget) {
      JS_ThrowRangeError(c, "SFImage data has more than %u pixels in one value",
                         ScriptEngine::kMaxMFLength);
      return img;
    }
    pixelBudget -= count;
    img.data.reserve(count * static_cast<std::size_t>(nc));
    for (uint32_t p = 0; p < count; ++p) {
      JsValue cell(c, JS_GetPropertyUint32(c, arr.get(), p));
      // Bitwise operators make a pixel with a high red byte negative: wrap it.
      uint32_t packed = 0;
      if (cell.isException() || JS_ToUint32(c, &packed, cell.get()) < 0) break;
      for (int b = nc - 1; b >= 0; --b)
        img.data.push_back(
            static_cast<unsigned char>((packed >> (8 * b)) & 0xFF));
    }
  }
  return img;
}

// pushValue: std::any -> JS, by X3DFieldType. Returns an owned JSValue (the
// caller wraps it or hands it where QuickJS takes ownership). Mirrors the
// Duktape backend's ecmascript::pushValue case-for-case.

JSValue pushValue(JSContext *ctx, const std::any &value, X3DFieldType type) {
  // An empty value reads as the type's §5.3 default (SFTime -1, identity
  // matrices, ...); the per-case fallbacks cover the types it leaves empty.
  const std::any defaulted = value.has_value() ? std::any{} : fieldTypeDefault(type);
  const std::any &v = value.has_value() ? value : defaulted;
  const bool has = v.has_value();
  switch (type) {
    // scalars
    case X3DFieldType::SFBool:
      return JS_NewBool(ctx, has && std::any_cast<SFBool>(v));
    case X3DFieldType::SFInt32:
      return JS_NewInt32(ctx, has ? std::any_cast<SFInt32>(v) : 0);
    case X3DFieldType::SFFloat:
      return JS_NewFloat64(ctx,
                           has ? static_cast<double>(std::any_cast<SFFloat>(v))
                               : 0.0);
    case X3DFieldType::SFDouble:
      return JS_NewFloat64(ctx, has ? std::any_cast<SFDouble>(v) : 0.0);
    case X3DFieldType::SFTime:
      return JS_NewFloat64(ctx, has ? std::any_cast<SFTime>(v) : 0.0);
    case X3DFieldType::SFString: {
      // Keep the std::any temporary alive until
      // JS_NewString has copied the bytes.
      SFString s = has ? std::any_cast<SFString>(v) : SFString{};
      return JS_NewStringLen(ctx, s.c_str(), s.size());
    }
    // structured SF
    case X3DFieldType::SFVec2f:
      return pushSFVec2f(ctx, has ? std::any_cast<SFVec2f>(v) : SFVec2f{});
    case X3DFieldType::SFVec2d:
      return pushSFVec2d(ctx, has ? std::any_cast<SFVec2d>(v) : SFVec2d{});
    case X3DFieldType::SFVec3f:
      return pushSFVec3f(ctx, has ? std::any_cast<SFVec3f>(v) : SFVec3f{});
    case X3DFieldType::SFVec3d:
      return pushSFVec3d(ctx, has ? std::any_cast<SFVec3d>(v) : SFVec3d{});
    case X3DFieldType::SFVec4f:
      return pushSFVec4f(ctx, has ? std::any_cast<SFVec4f>(v) : SFVec4f{});
    case X3DFieldType::SFVec4d:
      return pushSFVec4d(ctx, has ? std::any_cast<SFVec4d>(v) : SFVec4d{});
    case X3DFieldType::SFQuaternion:
      return pushSFQuaternion(ctx, has ? std::any_cast<SFQuaternion>(v) : SFQuaternion{});
    case X3DFieldType::SFColor:
      return pushSFColor(ctx, has ? std::any_cast<SFColor>(v) : SFColor{});
    case X3DFieldType::SFColorRGBA:
      return pushSFColorRGBA(ctx,
                             has ? std::any_cast<SFColorRGBA>(v) : SFColorRGBA{});
    case X3DFieldType::SFRotation:
      return pushSFRotation(ctx,
                            has ? std::any_cast<SFRotation>(v) : SFRotation{0, 0, 1, 0});
    case X3DFieldType::SFNode:
      return pushNode(ctx, has ? std::any_cast<SFNode>(v) : SFNode{});
    // MF
    case X3DFieldType::MFBool: {
      MFBool d = has ? std::any_cast<MFBool>(v) : MFBool{};
      return pushMF(ctx, "MFBool", d, [](JSContext *c, bool b) { return JS_NewBool(c, b); });
    }
    case X3DFieldType::MFInt32: {
      MFInt32 d = has ? std::any_cast<MFInt32>(v) : MFInt32{};
      return pushMF(ctx, "MFInt32", d, [](JSContext *c, int x) { return JS_NewInt32(c, x); });
    }
    case X3DFieldType::MFFloat: {
      MFFloat d = has ? std::any_cast<MFFloat>(v) : MFFloat{};
      return pushMF(ctx, "MFFloat", d, [](JSContext *c, float x) {
        return JS_NewFloat64(c, static_cast<double>(x));
      });
    }
    case X3DFieldType::MFDouble: {
      MFDouble d = has ? std::any_cast<MFDouble>(v) : MFDouble{};
      return pushMF(ctx, "MFDouble", d,
                    [](JSContext *c, double x) { return JS_NewFloat64(c, x); });
    }
    case X3DFieldType::MFTime: {
      MFTime d = has ? std::any_cast<MFTime>(v) : MFTime{};
      return pushMF(ctx, "MFTime", d,
                    [](JSContext *c, double x) { return JS_NewFloat64(c, x); });
    }
    case X3DFieldType::MFString: {
      MFString d = has ? std::any_cast<MFString>(v) : MFString{};
      return pushMF(ctx, "MFString", d, [](JSContext *c, const std::string &s) {
        return JS_NewStringLen(c, s.c_str(), s.size());
      });
    }
    case X3DFieldType::MFColor: {
      MFColor d = has ? std::any_cast<MFColor>(v) : MFColor{};
      return pushMF(ctx, "MFColor", d, pushSFColor);
    }
    case X3DFieldType::MFColorRGBA: {
      MFColorRGBA d = has ? std::any_cast<MFColorRGBA>(v) : MFColorRGBA{};
      return pushMF(ctx, "MFColorRGBA", d, pushSFColorRGBA);
    }
    case X3DFieldType::MFVec2f: {
      MFVec2f d = has ? std::any_cast<MFVec2f>(v) : MFVec2f{};
      return pushMF(ctx, "MFVec2f", d, pushSFVec2f);
    }
    case X3DFieldType::MFVec2d: {
      MFVec2d d = has ? std::any_cast<MFVec2d>(v) : MFVec2d{};
      return pushMF(ctx, "MFVec2d", d, pushSFVec2d);
    }
    case X3DFieldType::MFVec3f: {
      if (!has) return JS_NewArray(ctx);
      return pushMF(ctx, "MFVec3f", std::any_cast<const MFVec3f &>(v), pushSFVec3f);
    }
    case X3DFieldType::MFVec3d: {
      MFVec3d d = has ? std::any_cast<MFVec3d>(v) : MFVec3d{};
      return pushMF(ctx, "MFVec3d", d, pushSFVec3d);
    }
    case X3DFieldType::MFVec4f: {
      MFVec4f d = has ? std::any_cast<MFVec4f>(v) : MFVec4f{};
      return pushMF(ctx, "MFVec4f", d, pushSFVec4f);
    }
    case X3DFieldType::MFVec4d: {
      MFVec4d d = has ? std::any_cast<MFVec4d>(v) : MFVec4d{};
      return pushMF(ctx, "MFVec4d", d, pushSFVec4d);
    }
    case X3DFieldType::MFQuaternion: {
      MFQuaternion d = has ? std::any_cast<MFQuaternion>(v) : MFQuaternion{};
      return pushMF(ctx, "MFQuaternion", d, pushSFQuaternion);
    }
    case X3DFieldType::MFRotation: {
      MFRotation d = has ? std::any_cast<MFRotation>(v) : MFRotation{};
      return pushMF(ctx, "MFRotation", d, pushSFRotation);
    }
    case X3DFieldType::MFNode: {
      MFNode d = has ? std::any_cast<MFNode>(v) : MFNode{};
      return pushMF(ctx, "MFNode", d, pushNode);
    }
    // matrices: flat row-major arrays
    case X3DFieldType::SFMatrix3f:
      return pushSFMatrix<SFMatrix3f, 3>(
          ctx, has ? std::any_cast<SFMatrix3f>(v) : SFMatrix3f{}, "SFMatrix3f");
    case X3DFieldType::SFMatrix4f:
      return pushSFMatrix<SFMatrix4f, 4>(
          ctx, has ? std::any_cast<SFMatrix4f>(v) : SFMatrix4f{}, "SFMatrix4f");
    case X3DFieldType::SFMatrix3d:
      return pushSFMatrix<SFMatrix3d, 3>(
          ctx, has ? std::any_cast<SFMatrix3d>(v) : SFMatrix3d{}, "SFMatrix3d");
    case X3DFieldType::SFMatrix4d:
      return pushSFMatrix<SFMatrix4d, 4>(
          ctx, has ? std::any_cast<SFMatrix4d>(v) : SFMatrix4d{}, "SFMatrix4d");
    // images
    case X3DFieldType::SFImage:
      return pushSFImage(ctx, has ? std::any_cast<SFImage>(v) : SFImage{});
    case X3DFieldType::MFImage: {
      MFImage d = has ? std::any_cast<MFImage>(v) : MFImage{};
      return pushMF(ctx, "MFImage", d, pushSFImage);
    }
    // MF matrices: arrays of flat row-major matrices
    case X3DFieldType::MFMatrix3f: {
      MFMatrix3f d = has ? std::any_cast<MFMatrix3f>(v) : MFMatrix3f{};
      return pushMF(ctx, "MFMatrix3f", d, [](JSContext *c, const SFMatrix3f &m) {
        return pushSFMatrix<SFMatrix3f, 3>(c, m, "SFMatrix3f");
      });
    }
    case X3DFieldType::MFMatrix4f: {
      MFMatrix4f d = has ? std::any_cast<MFMatrix4f>(v) : MFMatrix4f{};
      return pushMF(ctx, "MFMatrix4f", d, [](JSContext *c, const SFMatrix4f &m) {
        return pushSFMatrix<SFMatrix4f, 4>(c, m, "SFMatrix4f");
      });
    }
    case X3DFieldType::MFMatrix3d: {
      MFMatrix3d d = has ? std::any_cast<MFMatrix3d>(v) : MFMatrix3d{};
      return pushMF(ctx, "MFMatrix3d", d, [](JSContext *c, const SFMatrix3d &m) {
        return pushSFMatrix<SFMatrix3d, 3>(c, m, "SFMatrix3d");
      });
    }
    case X3DFieldType::MFMatrix4d: {
      MFMatrix4d d = has ? std::any_cast<MFMatrix4d>(v) : MFMatrix4d{};
      return pushMF(ctx, "MFMatrix4d", d, [](JSContext *c, const SFMatrix4d &m) {
        return pushSFMatrix<SFMatrix4d, 4>(c, m, "SFMatrix4d");
      });
    }
    default:
      // Unsupported/exotic type (enums): JS undefined.
      return JS_UNDEFINED;
  }
}

// toValue: JS -> std::any, by X3DFieldType. Mirrors the Duktape
// ecmascript::toValue case-for-case.

std::any toValue(JSContext *ctx, JSValueConst i, X3DFieldType type) {
  switch (type) {
    case X3DFieldType::SFBool:
      return SFBool(toBool(ctx, i));
    case X3DFieldType::SFInt32:
      return SFInt32(toInt32(ctx, i));
    case X3DFieldType::SFFloat:
      return SFFloat((float)toNumber(ctx, i));
    case X3DFieldType::SFDouble:
      return SFDouble(toNumber(ctx, i));
    case X3DFieldType::SFTime:
      return SFTime(toNumber(ctx, i));
    case X3DFieldType::SFString:
      return toStdString(ctx, i);
    case X3DFieldType::SFVec2f: return toSFVec2f(ctx, i);
    case X3DFieldType::SFVec2d: return toSFVec2d(ctx, i);
    case X3DFieldType::SFVec3f: return toSFVec3f(ctx, i);
    case X3DFieldType::SFVec3d: return toSFVec3d(ctx, i);
    case X3DFieldType::SFVec4f: return toSFVec4f(ctx, i);
    case X3DFieldType::SFVec4d: return toSFVec4d(ctx, i);
    case X3DFieldType::SFQuaternion: return toSFQuaternion(ctx, i);
    case X3DFieldType::SFColor: return toSFColor(ctx, i);
    case X3DFieldType::SFColorRGBA: return toSFColorRGBA(ctx, i);
    case X3DFieldType::SFRotation: return toSFRotation(ctx, i);
    case X3DFieldType::SFNode:
      return extractNode(ctx, i);
    case X3DFieldType::MFBool:
      return toMF<MFBool>(ctx, i, X3DFieldType::MFBool, [](JSContext *c, JSValueConst j) {
        return SFBool(toBool(c, j));
      });
    case X3DFieldType::MFInt32:
      return toMF<MFInt32>(ctx, i, X3DFieldType::MFInt32, [](JSContext *c, JSValueConst j) {
        return SFInt32(toInt32(c, j));
      });
    case X3DFieldType::MFFloat:
      return toMF<MFFloat>(ctx, i, X3DFieldType::MFFloat, [](JSContext *c, JSValueConst j) {
        return SFFloat((float)toNumber(c, j));
      });
    case X3DFieldType::MFDouble:
      return toMF<MFDouble>(ctx, i, X3DFieldType::MFDouble, [](JSContext *c, JSValueConst j) {
        return SFDouble(toNumber(c, j));
      });
    case X3DFieldType::MFTime:
      return toMF<MFTime>(ctx, i, X3DFieldType::MFTime, [](JSContext *c, JSValueConst j) {
        return SFTime(toNumber(c, j));
      });
    case X3DFieldType::MFString:
      return toMF<MFString>(ctx, i, X3DFieldType::MFString,
                            [left = ScriptEngine::kMaxMFStringBytes](JSContext *c, JSValueConst j) mutable {
        std::string text = toStdString(c, j);
        if (text.size() > left) {
          JS_ThrowRangeError(c, "MFString value has over %zu bytes of text", ScriptEngine::kMaxMFStringBytes);
          return std::string();
        }
        left -= text.size();
        return text;
      });
    case X3DFieldType::MFColor:
      return toMF<MFColor>(ctx, i, X3DFieldType::MFColor, toSFColor);
    case X3DFieldType::MFColorRGBA:
      return toMF<MFColorRGBA>(ctx, i, X3DFieldType::MFColorRGBA, toSFColorRGBA);
    case X3DFieldType::MFVec2f:
      return toMF<MFVec2f>(ctx, i, X3DFieldType::MFVec2f, toSFVec2f);
    case X3DFieldType::MFVec2d:
      return toMF<MFVec2d>(ctx, i, X3DFieldType::MFVec2d, toSFVec2d);
    case X3DFieldType::MFVec3f:
      return toMF<MFVec3f>(ctx, i, X3DFieldType::MFVec3f, toSFVec3f);
    case X3DFieldType::MFVec3d:
      return toMF<MFVec3d>(ctx, i, X3DFieldType::MFVec3d, toSFVec3d);
    case X3DFieldType::MFVec4f:
      return toMF<MFVec4f>(ctx, i, X3DFieldType::MFVec4f, toSFVec4f);
    case X3DFieldType::MFVec4d:
      return toMF<MFVec4d>(ctx, i, X3DFieldType::MFVec4d, toSFVec4d);
    case X3DFieldType::MFQuaternion:
      return toMF<MFQuaternion>(ctx, i, X3DFieldType::MFQuaternion, toSFQuaternion);
    case X3DFieldType::MFRotation:
      return toMF<MFRotation>(ctx, i, X3DFieldType::MFRotation, toSFRotation);
    case X3DFieldType::MFNode:
      return toMF<MFNode>(ctx, i, X3DFieldType::MFNode, [](JSContext *c, JSValueConst j) {
        return extractNode(c, j);
      });
    case X3DFieldType::SFMatrix3f:
      return toSFMatrix<SFMatrix3f, 3, float>(ctx, i);
    case X3DFieldType::SFMatrix4f:
      return toSFMatrix<SFMatrix4f, 4, float>(ctx, i);
    case X3DFieldType::SFMatrix3d:
      return toSFMatrix<SFMatrix3d, 3, double>(ctx, i);
    case X3DFieldType::SFMatrix4d:
      return toSFMatrix<SFMatrix4d, 4, double>(ctx, i);
    case X3DFieldType::SFImage:
      {
        std::size_t budget = ScriptEngine::kMaxMFLength;
        return toSFImage(ctx, i, budget);
      }
    case X3DFieldType::MFImage:
      {
        std::size_t budget = ScriptEngine::kMaxMFLength;
        return toMF<MFImage>(ctx, i, X3DFieldType::MFImage, [&budget](JSContext *c, JSValueConst v) {
          return toSFImage(c, v, budget);
        });
      }
    case X3DFieldType::MFMatrix3f:
      return toMF<MFMatrix3f>(ctx, i, X3DFieldType::MFMatrix3f, [](JSContext *c, JSValueConst j) {
        return toSFMatrix<SFMatrix3f, 3, float>(c, j);
      });
    case X3DFieldType::MFMatrix4f:
      return toMF<MFMatrix4f>(ctx, i, X3DFieldType::MFMatrix4f, [](JSContext *c, JSValueConst j) {
        return toSFMatrix<SFMatrix4f, 4, float>(c, j);
      });
    case X3DFieldType::MFMatrix3d:
      return toMF<MFMatrix3d>(ctx, i, X3DFieldType::MFMatrix3d, [](JSContext *c, JSValueConst j) {
        return toSFMatrix<SFMatrix3d, 3, double>(c, j);
      });
    case X3DFieldType::MFMatrix4d:
      return toMF<MFMatrix4d>(ctx, i, X3DFieldType::MFMatrix4d, [](JSContext *c, JSValueConst j) {
        return toSFMatrix<SFMatrix4d, 4, double>(c, j);
      });
    default:
      return {};
  }
}

} // namespace

// Impl — all QuickJS state lives here (keeps the header QuickJS-free).

namespace {
// Property hooks of the X3DNode handle class (defined with the Browser code).
JSClassExoticMethods *nodeExoticMethods();
} // namespace

struct QuickJsBackend::Impl {
  // Call budget (ScriptEngine::setCallBudget) of one script. QuickJS polls the
  // interrupt handler while running bytecode; a nonzero return raises an
  // uncatchable "interrupted" error.
  struct Budget {
    bool armed = false;
    std::chrono::steady_clock::time_point deadline{};
  };

  // One loaded script's state. Each script owns its JSRuntime (heap, memory
  // cap, interrupt handler) as well as its JSContext, the same model as the
  // Duktape backend's one heap per script: one script cannot spend another's
  // memory budget, and its deadline is never shared.
  struct Entry {
    JSRuntime *rt = nullptr;    // owned; freed after ctx
    JSContext *ctx = nullptr;   // owned; freed in shutdown()/destructor
    x3d::nodes::X3DNode *node = nullptr;    // owning Script node (not owned here)
    SaiContext *sai = nullptr;  // SAI surface (not owned here)
    std::unique_ptr<Budget> budget;  // stable address: the interrupt opaque
    std::unique_ptr<CtxState> state;  // stable address: the context opaque
    std::unique_ptr<NodeClass> nodes; // stable address: the runtime opaque
    // Each outputOnly field's value as this program last emitted it
    // (see readbackAuthorGlobals).
    std::unordered_map<std::string, std::any> lastOutput;
    // Script code may have run since the last complete readback. Without it
    // the author globals still hold what that readback saw.
    bool unread = true;
    // The author fields and the atom of each one's name (authorFields()).
    std::shared_ptr<const std::vector<FieldInfo>> fields{};
    std::vector<JSAtom> names{};
    // Names looked up at every event or tick, made at the first use.
    JSAtom prepareEvents = JS_ATOM_NULL;
    JSAtom eventsProcessed = JS_ATOM_NULL;
    JSAtom assigned = JS_ATOM_NULL;
    // The thread that last entered this runtime. QuickJS measures its stack
    // limit from that thread's stack, so a host that moves the session to
    // another thread (ADR-0125) must move the limit with it.
    std::thread::id thread = std::this_thread::get_id();
  };

  // Called at every entry into a script's runtime. A thread change cannot
  // happen while a call is inside the runtime: one thread at a time uses it.
  static void enter(Entry &e) {
    const auto self = std::this_thread::get_id();
    if (e.thread == self) return;
    if (e.rt) {
      JS_UpdateStackTop(e.rt);
      fitStackLimit(e.rt);
    }
    e.thread = self;
  }

  ScriptHandle nextHandle = 1;  // start at 1 so 0 stays kInvalidScriptHandle
  std::unordered_map<ScriptHandle, Entry> entries;

  // Every script runtime allocates through these, with the engine's
  // MemoryTotal as opaque, so the sum over all scripts has a cap
  // (ScriptEngine::setTotalMemoryLimit). QuickJS itself still enforces the
  // per-script cap (JS_SetMemoryLimit) with the sizes these report. A script
  // starts with thousands of small blocks, so where the C library knows a
  // block's size it is asked; elsewhere each block carries a header holding it.
#if defined(__APPLE__) || defined(__linux__) || defined(__EMSCRIPTEN__) || defined(_WIN32)
  static constexpr std::size_t kHeader = 0;
  static std::size_t sizeOf(const void *ptr) {
#if defined(__APPLE__)
    return malloc_size(ptr);
#elif defined(_WIN32)
    return _msize(const_cast<void *>(ptr));
#else
    return malloc_usable_size(const_cast<void *>(ptr));
#endif
  }
  static void setSize(void *, std::size_t) {}
#else
  static constexpr std::size_t kHeader = alignof(std::max_align_t);
  static std::size_t sizeOf(const void *ptr) {
    std::size_t n = 0;
    std::memcpy(&n, static_cast<const unsigned char *>(ptr) - kHeader, sizeof n);
    return n;
  }
  static void setSize(void *ptr, std::size_t size) {
    std::memcpy(static_cast<unsigned char *>(ptr) - kHeader, &size, sizeof size);
  }
#endif
  // The script's part of a new block of kHeader + `size` bytes, counted.
  static void *counted(ScriptEngine::MemoryTotal &total, void *base, std::size_t size) {
    if (!base) return nullptr;
    void *ptr = static_cast<unsigned char *>(base) + kHeader;
    setSize(ptr, size);
    total.used += sizeOf(ptr);
    return ptr;
  }
  static void *totalMalloc(void *opaque, std::size_t size) {
    auto &total = *static_cast<ScriptEngine::MemoryTotal *>(opaque);
    return total.fits(size) ? counted(total, std::malloc(kHeader + size), size) : nullptr;
  }
  static void *totalCalloc(void *opaque, std::size_t count, std::size_t size) {
    if (size && count > std::numeric_limits<std::size_t>::max() / size) return nullptr;
    size *= count;
    auto &total = *static_cast<ScriptEngine::MemoryTotal *>(opaque);
    return total.fits(size) ? counted(total, std::calloc(1, kHeader + size), size) : nullptr;
  }
  static void totalFree(void *opaque, void *ptr) {
    if (!ptr) return;
    static_cast<ScriptEngine::MemoryTotal *>(opaque)->used -= sizeOf(ptr);
    std::free(static_cast<unsigned char *>(ptr) - kHeader);
  }
  static void *totalRealloc(void *opaque, void *ptr, std::size_t size) {
    if (!ptr) return totalMalloc(opaque, size);
    if (size == 0) {
      totalFree(opaque, ptr);
      return nullptr;
    }
    auto &total = *static_cast<ScriptEngine::MemoryTotal *>(opaque);
    const std::size_t old = sizeOf(ptr);
    if (size > old && !total.fits(size - old)) return nullptr;
    void *grown = std::realloc(static_cast<unsigned char *>(ptr) - kHeader, kHeader + size);
    if (!grown) return nullptr;
    total.used -= old;
    return counted(total, grown, size);
  }
  static std::size_t usableSize(const void *ptr) { return ptr ? sizeOf(ptr) : 0; }

  static int interruptHandler(JSRuntime *, void *opaque) {
    const auto *b = static_cast<const Budget *>(opaque);
    return b->armed && std::chrono::steady_clock::now() >= b->deadline;
  }

  // A fresh runtime for one script: memory cap, interrupt handler on `budget`,
  // and the native SFNode handle class (see pushNode), kept in `nodes`.
  static JSRuntime *newRuntime(Budget &budget, NodeClass &nodes, std::size_t memoryLimit,
                               ScriptEngine::MemoryTotal &total) {
    static const JSMallocFunctions kTotalMalloc{&totalCalloc, &totalMalloc,
                                                &totalFree, &totalRealloc,
                                                &usableSize};
    JSRuntime *rt = JS_NewRuntime2(&kTotalMalloc, &total);
    if (!rt) return nullptr;
    // 0 = unlimited, as in QuickJS itself.
    JS_SetMemoryLimit(rt, memoryLimit);
    fitStackLimit(rt);
    JS_SetInterruptHandler(rt, &Impl::interruptHandler, &budget);
    JS_NewClassID(rt, &nodes.id);
    JSClassDef def{};
    def.class_name = "X3DNode";
    def.exotic = nodeExoticMethods();
    def.finalizer = finalizeNode;
    JS_NewClass(rt, nodes.id, &def);
    JS_SetRuntimeOpaque(rt, &nodes);
    return rt;
  }

  static void freeEntry(Entry &e) {
    enter(e); // finalizers run on the freeing thread
    if (e.ctx && e.state) {
      JS_FreeValue(e.ctx, std::exchange(e.state->protos, JS_UNDEFINED));
#ifdef X3D_MFVEC3F_BENCH
      JS_FreeValue(e.ctx, std::exchange(e.state->resizable, JS_UNDEFINED));
#endif
      JS_FreeValue(e.ctx, std::exchange(e.state->slots, JS_UNDEFINED));
      JS_FreeValue(e.ctx, std::exchange(e.state->nodeMethods, JS_UNDEFINED));
      JS_FreeValue(e.ctx, std::exchange(e.state->objectProto, JS_UNDEFINED));
      for (auto &layout : e.state->layouts) layout.free(e.ctx);
      for (auto &name : e.state->components)
        JS_FreeAtom(e.ctx, std::exchange(name, JS_ATOM_NULL));
      for (JSAtom name : e.names) JS_FreeAtom(e.ctx, name);
      e.names.clear();
      for (JSAtom *name : {&e.prepareEvents, &e.eventsProcessed, &e.assigned})
        JS_FreeAtom(e.ctx, std::exchange(*name, JS_ATOM_NULL));
    }
    if (e.ctx) JS_FreeContext(e.ctx);
    if (e.rt) JS_FreeRuntime(e.rt);
    e.ctx = nullptr;
    e.rt = nullptr;
  }

  ~Impl() {
    for (auto &[handle, e] : entries) freeEntry(e);
    entries.clear();
  }

  Entry *entryFor(ScriptHandle handle) {
    auto it = entries.find(handle);
    if (it == entries.end()) return nullptr;
    enter(it->second);
    return &it->second;
  }

  // Look up a global by name; returns an owned JsValue (UNDEFINED if absent).
  JsValue getGlobal(JSContext *ctx, JSAtom name) {
    JsValue global(ctx, JS_GetGlobalObject(ctx));
    return JsValue(ctx, JS_GetProperty(ctx, global.get(), name));
  }

  // `slot`, holding the atom of `name`.
  static JSAtom cachedAtom(JSContext *ctx, JSAtom &slot, const char *name) {
    if (slot == JS_ATOM_NULL) slot = JS_NewAtom(ctx, name);
    return slot;
  }

  // The script's author fields, with e.names[i] the name of field i. The list
  // is replaced when a field is declared, so callers hold their own reference.
  static std::shared_ptr<const std::vector<FieldInfo>> authorFields(Entry &e) {
    auto fields = e.sai->context().authorFields().authorFieldList(*e.node);
    if (e.fields != fields) {
      for (JSAtom name : e.names) JS_FreeAtom(e.ctx, name);
      e.names.clear();
      e.names.reserve(fields->size());
      for (const FieldInfo &info : *fields)
        e.names.push_back(JS_NewAtom(e.ctx, info.x3dName.c_str()));
      // Out of memory: the pending exception fails this readback, and the next
      // one makes the names again.
      if (JS_HasException(e.ctx)) e.fields.reset();
      else e.fields = fields;
    }
    return fields;
  }

  // Set a global by name to `value` (consumes the value ref). A failed push
  // (JS_EXCEPTION, e.g. out of memory) leaves the global unchanged and the
  // exception pending for the caller's JS_HasException check.
  void setGlobal(JSContext *ctx, const char *name, JSValue value) {
    if (JS_IsException(value)) return;
    JsValue global(ctx, JS_GetGlobalObject(ctx));
    JS_SetPropertyStr(ctx, global.get(), name, value);  // consumes value
  }

  // Call a global function `name` with the values `makeArgs` returns, made (and
  // freed) here and only if the function exists. No-op if the global is missing
  // or not callable. Logs+clears any exception.
  template <std::size_t N, class MakeArgs>
  void callGlobal(Entry &e, const char *name, MakeArgs makeArgs) {
    JSAtom atom = JS_NewAtom(e.ctx, name);
    callGlobal<N>(e, atom, name, makeArgs);
    JS_FreeAtom(e.ctx, atom);
  }
  template <std::size_t N, class MakeArgs>
  void callGlobal(Entry &e, JSAtom atom, const char *name, MakeArgs makeArgs) {
    JSContext *ctx = e.ctx;
    JsValue fn = getGlobal(ctx, atom);
    if (fn.isException() || JS_HasException(ctx)) {  // e.g. a throwing global getter
      e.unread = true;
      logException(ctx, name);
      return;
    }
    if (!JS_IsFunction(ctx, fn.get())) return;
    e.unread = true;
    struct Args {
      JSContext *ctx;
      std::array<JSValue, N> values;
      ~Args() { for (JSValue value : values) JS_FreeValue(ctx, value); }
    } args{ctx, makeArgs(ctx)};
    if (JS_HasException(ctx)) { // no memory for the event's value
      logException(ctx, name);
      return;
    }
    JsValue ret(ctx, JS_Call(ctx, fn.get(), JS_UNDEFINED, static_cast<int>(N), args.values.data()));
    if (ret.isException()) logException(ctx, name);
  }

  void callGlobalNoArgs(Entry &e, const char *name) {
    callGlobal<0>(e, name, [](JSContext *) { return std::array<JSValue, 0>{}; });
  }

  // Author-field seeding and readback.

  // boxed initialValue -> JS global, per readable author field
  // (initializeOnly/inputOutput). Lets the script read its authored defaults.
  void seedAuthorGlobals(Entry &e) {
    JSContext *ctx = e.ctx;
    const FieldWriteOrder::Pause pause(e.state->writes);
    const auto fields = e.sai->context().authorFields().authorFieldList(*e.node);
    for (const FieldInfo &info : *fields) {
      if (!info.isReadable() || !info.get) continue;
      if (info.access == AccessType::OutputOnly) continue;  // seeded at install
      std::any v = info.get(*e.node);
      // A field declared without a value holds its type's default (ISO 19775-1 §5).
      if (!v.has_value()) v = fieldTypeDefault(info.type);
      if (!v.has_value()) continue;
      setGlobal(ctx, info.x3dName.c_str(), pushValue(ctx, v, info.type));
      // The script's top level may have made this global a throwing setter.
      if (JS_HasException(ctx))
        logException(ctx, ("seed of '" + info.x3dName + "'").c_str());
    }
  }

  // Read an outputOnly field's assigned flag (installOutputFields); clear
  // it when `clear`.
  bool assignedFlag(Entry &e, JSAtom name, bool clear) {
    JSContext *ctx = e.ctx;
    const CtxState *state = stateOf(ctx);
    if (!state || !JS_IsObject(state->slots)) return false;
    JsValue slot(ctx, JS_GetProperty(ctx, state->slots, name));
    if (!JS_IsObject(slot.get())) return false;
    const JSAtom key = cachedAtom(ctx, e.assigned, "assigned");
    JsValue flag(ctx, JS_GetProperty(ctx, slot.get(), key));
    const bool assigned = JS_ToBool(ctx, flag.get()) > 0;
    if (assigned && clear) JS_SetProperty(ctx, slot.get(), key, JS_FALSE);
    return assigned;
  }

  /// Charge an output before it is stored; past the cap it is logged and dropped.
  static bool charge(Entry &e, const std::string &field, const std::any &value) {
    try {
      e.sai->chargeOwnField(field, value);
      return true;
    } catch (const std::length_error &error) {
      e.unread = true;  // tried again at the next readback
      e.sai->printError("readback of '" + field + "' error: " + error.what() + "\n");
      return false;
    }
  }

  // JS global -> store + cascade event, per readable author field
  // (outputOnly/inputOutput) the script wrote, in the order of the first
  // assignment to each. A field changed only in place (`out.x = 1`) follows
  // them, in declaration order. Suppresses no-op re-emits.
  // Does nothing when no script code ran since the last readback: a Script
  // without prepareEvents() or eventsProcessed() pays for neither.
  void readbackAuthorGlobals(Entry &e) {
    if (!e.unread) return;
    e.unread = false;
    JSContext *ctx = e.ctx;
    const auto fields = authorFields(e);
    e.state->writes.take(*fields, [&](std::size_t i) {
      const FieldInfo &info = (*fields)[i];
      // initializeOnly is readable but has no output: skip it rather than
      // convert (possibly large) arrays and run script getters every callback.
      if (info.access != AccessType::OutputOnly && info.access != AccessType::InputOutput) return;
      // Reading the global and converting it can run script code (an
      // accessor, toJSON, getters, a Proxy trap). QuickJS reports a throw there
      // as a pending exception, not a crash, but the conversion would carry on
      // and emit whatever it half-read. Any pending exception drops this
      // field's event for this callback (logged and cleared), nothing else.
      const auto failed = [&] {
        e.unread = true;  // tried again at the next readback
        logException(ctx, ("readback of '" + info.x3dName + "'").c_str());
      };
      JsValue g = getGlobal(ctx, e.names[i]);
      if (g.isException() || JS_HasException(ctx)) {
        failed();
        return;
      }
      // outputOnly: an assignment since the last readback always emits, even
      // with the same value (§29.2.4 / ISO 19777-1). Without one, the field
      // emits only if the script changed it in place (`out.x = 1`,
      // `out[0] = 1`), so a value assigned on an earlier call is not re-sent.
      // The flag is cleared only once the value has been read: a conversion
      // that throws leaves the assignment pending for the next readback.
      const bool assigned = info.access == AccessType::OutputOnly &&
                            assignedFlag(e, e.names[i], /*clear=*/false);
      if (g.isUndefined()) {  // not defined / never assigned
        if (assigned) assignedFlag(e, e.names[i], /*clear=*/true);
        return;
      }
      // Otherwise suppress a no-op re-emit: for inputOutput the JS global is
      // an echo of the value the field already holds; for an unassigned
      // outputOnly it is the value last emitted.
      if (info.access == AccessType::OutputOnly) {
        // An unassigned outputOnly global emits only when it differs from
        // what this program last emitted (an in-place change), so a fresh
        // program does not re-send its defaults over an earlier program's.
#ifdef X3D_MFVEC3F_BENCH
        const bool packed = info.type == X3DFieldType::MFVec3f &&
                            (JS_GetTypedArrayType(g.get()) >= 0 || JS_IsArrayBuffer(g.get()) ||
                             JS_IsDataView(g.get()) ||
                             JS_GetClassID(g.get()) == e.state->sharedBuffer);
        std::any current = packed ? std::any(packedOutput(ctx, g.get(), e.state->resizable))
                                  : toValue(ctx, g.get(), info.type);
#else
        std::any current = toValue(ctx, g.get(), info.type);
#endif
        if (JS_HasException(ctx)) {
          failed();
          return;
        }
        if (assigned) assignedFlag(e, e.names[i], /*clear=*/true);
        if (!current.has_value()) return;
        // Compare as field values, not JSON text: JSON writes every node as
        // {} and NaN/Infinity as null, which would drop real changes.
        if (!assigned) {
          const auto last = e.lastOutput.find(info.x3dName);
          if (last != e.lastOutput.end()
                  ? sameFieldValue(info.type, current, last->second)
                  : sameFieldValue(info.type, current, fieldTypeDefault(info.type)))
            return;
        }
        if (!charge(e, info.x3dName, current)) return;
        e.lastOutput[info.x3dName] = current;
        e.sai->setField(e.node, info.x3dName, current);
        return;
      }
      // inputOutput: convert once, then drop an echo of the value the field
      // already holds (or, never emitted / declared without a value, of the
      // type default the global was seeded with). Compare in the field's own
      // type: a script number is a double and an SFFloat component a float.
      std::any value = toValue(ctx, g.get(), info.type);
      if (JS_HasException(ctx)) {
        failed();
        return;
      }
      if (!value.has_value()) return;
      std::any prev = e.sai->context().authorFields().getValue(*e.node, info.x3dName);
      if (!prev.has_value()) prev = fieldTypeDefault(info.type);
      if (prev.has_value() && sameFieldValue(info.type, value, prev)) return;
      if (!charge(e, info.x3dName, value)) return;
      e.sai->context().authorFields().setValue(*e.node, info.x3dName, value);
      e.sai->setField(e.node, info.x3dName, value);
    });
  }
};

// Browser global — native callbacks bound to the script's SaiContext (saiOf).

namespace {

JSValue browser_print(JSContext *ctx, JSValueConst, int argc,
                      JSValueConst *argv) {
  SaiContext *sai = saiOf(ctx);
  if (sai && argc > 0) {
    const char *s = JS_ToCString(ctx, argv[0]);
    if (!s) return JS_EXCEPTION;  // a throwing toString
    sai->print(s);
    JS_FreeCString(ctx, s);
  }
  return JS_UNDEFINED;
}

JSValue browser_getName(JSContext *ctx, JSValueConst, int, JSValueConst *) {
  SaiContext *sai = saiOf(ctx);
  return JS_NewString(ctx, sai ? sai->getName().c_str() : "");
}

JSValue browser_getVersion(JSContext *ctx, JSValueConst, int, JSValueConst *) {
  SaiContext *sai = saiOf(ctx);
  return JS_NewString(ctx, sai ? sai->getVersion().c_str() : "");
}

JSValue browser_getCurrentTime(JSContext *ctx, JSValueConst, int,
                               JSValueConst *) {
  SaiContext *sai = saiOf(ctx);
  return JS_NewFloat64(ctx, sai && sai->active() ? sai->currentTime() : 0.0);
}

JSValue browser_getCurrentFrameRate(JSContext *ctx, JSValueConst, int,
                                    JSValueConst *) {
  SaiContext *sai = saiOf(ctx);
  return JS_NewFloat64(ctx, sai ? sai->currentFrameRate() : 0.0);
}

// addRoute / deleteRoute(fromNode, fromField, toNode, toField). Missing
// arguments read as undefined (QuickJS pads argv to the declared length), so
// they fail as INVALID_NODE like Duktape. A field name whose string
// conversion throws propagates that exception.
template <typename Op>
JSValue routeOp(JSContext *ctx, int argc, JSValueConst *argv, const char *what, Op op) {
  SaiContext *sai = saiOf(ctx);
  if (!sai) return JS_UNDEFINED;
  JSValueConst arg[4] = {JS_UNDEFINED, JS_UNDEFINED, JS_UNDEFINED, JS_UNDEFINED};
  for (int i = 0; i < 4 && i < argc; ++i) arg[i] = argv[i];
  const char *fromField = JS_ToCString(ctx, arg[1]);
  if (!fromField) return JS_EXCEPTION;
  const char *toField = JS_ToCString(ctx, arg[3]);
  if (!toField) {
    JS_FreeCString(ctx, fromField);
    return JS_EXCEPTION;
  }
  JSValue result = JS_UNDEFINED;
  try {
    SFNode from = extractNode(ctx, arg[0]);
    SFNode to = extractNode(ctx, arg[2]);
    op(*sai, from.get(), fromField, to.get(), toField);
  } catch (const std::exception &e) {
    result = JS_ThrowTypeError(ctx, "%s: %s", what, e.what());
  }
  JS_FreeCString(ctx, fromField);
  JS_FreeCString(ctx, toField);
  return result;
}

JSValue browser_addRoute(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
  return routeOp(ctx, argc, argv, "addRoute",
                 [](SaiContext &sai, X3DNode *from, const char *ff, X3DNode *to,
                    const char *tf) { sai.addRoute(from, ff, to, tf); });
}

// SFNode field access (ISO/IEC 19777-1: an SFNode's properties are the node's
// fields), as exotic property hooks on the native X3DNode class. Same rules as
// the Duktape Proxy traps: reads go through SaiContext::getField, writes
// through SaiContext::setField (directOutput gate); unknown names read as
// undefined, a write to an unknown or non-input field throws.
// String form of a node handle, so `'' + node` and print(node) work.
JSValue node_toString(JSContext *ctx, JSValueConst self, int, JSValueConst *) {
  SFNode node = extractNode(ctx, self);
  const std::string text =
      node ? "[SFNode " + node->nodeTypeName() + "]" : std::string("[SFNode]");
  return JS_NewString(ctx, text.c_str());
}

void throwScriptError(JSContext *ctx, const std::string &message);

std::optional<uint32_t> arrayIndex(std::string_view key) {
  if (key.empty() || (key.size() > 1 && key.front() == '0')) return {};
  uint32_t index = 0;
  const auto end = key.data() + key.size();
  const auto [next, ec] = std::from_chars(key.data(), end, index);
  if (ec != std::errc{} || next != end || index == std::numeric_limits<uint32_t>::max())
    return {};
  return index;
}

// Extend an MF array to `end` elements of the field's SF default.
bool fillFieldGap(JSContext *ctx, JSValueConst array, int64_t end, X3DFieldType type) {
  int64_t start = 0;
  if (JS_GetLength(ctx, array, &start) < 0) return false;
  if (end <= start) return true;
  const auto elementType = mfElementType(type);
  const auto initial = fieldTypeDefault(elementType);
  for (auto i = start; i < end; ++i) {
    JSValue element = pushValue(ctx, initial, elementType);
    if (JS_IsException(element) || JS_SetPropertyInt64(ctx, array, i, element) < 0) return false;
  }
  return true;
}

// The Proxy `set` trap on an inputOutput field value read from a peer node
// (data: the node handle, the field name). A component, element index or MF
// `length` write updates the field through the direct-output queue; any other
// key is a local property of the snapshot. Mirrors the Duktape node_field_set.
JSValue node_field_set(JSContext *ctx, JSValueConst /*handler*/, int argc, JSValueConst *argv,
                       int /*magic*/, JSValueConst *data) {
  SaiContext *sai = saiOf(ctx);
  const SFNode node = extractNode(ctx, data[0]);
  if (!sai || !node) {
    throwScriptError(ctx, "SFNode: DISPOSED node field");
    return JS_EXCEPTION;
  }
  JSValueConst snapshot = argc > 0 ? argv[0] : JS_UNDEFINED;
  JSValueConst property = argc > 1 ? argv[1] : JS_UNDEFINED;
  JSValueConst assigned = argc > 2 ? argv[2] : JS_UNDEFINED;
  const char *fieldText = JS_ToCString(ctx, data[1]);
  if (!fieldText) return JS_EXCEPTION;
  const std::string field = fieldText;
  JS_FreeCString(ctx, fieldText);
  std::optional<FieldInfo> info;
  try {
    info = sai->fieldInfo(*node, field);
  } catch (const std::exception &) {
  }
  if (!info || info->access != AccessType::InputOutput || !info->get) {
    throwScriptError(ctx, "SFNode: INVALID_ACCESS_TYPE (the field is not writable)");
    return JS_EXCEPTION;
  }

  JSAtom atom = JS_ValueToAtom(ctx, property);
  if (atom == JS_ATOM_NULL) return JS_EXCEPTION;
  struct AtomGuard {
    JSContext *ctx;
    JSAtom atom;
    ~AtomGuard() { JS_FreeAtom(ctx, atom); }
  } atomGuard{ctx, atom};
  std::string key;
  const bool symbol = JS_IsSymbol(property);
  if (!symbol) {
    const char *text = JS_AtomToCString(ctx, atom);
    if (!text) return JS_EXCEPTION;
    key = text;
    JS_FreeCString(ctx, text);
  }
  const bool array = JS_IsArray(snapshot);
  const bool multi = std::string_view(codec::fieldTypeName(info->type)).starts_with("MF");
  const auto index = array && !symbol ? arrayIndex(key) : std::optional<uint32_t>{};
  const bool length = multi && !symbol && key == "length";
  // Keep reads at the committed value. Each write starts with any already
  // queued full value so fresh property lookups and older aliases merge.
  std::any value;
  try {
    value = sai->pendingDirectWrite(*node, info->x3dName);
    if (!value.has_value()) value = info->get(*node);
  } catch (const std::exception &e) {
    throwScriptError(ctx, std::string("SFNode: ") + e.what());
    return JS_EXCEPTION;
  }
  JsValue update(ctx, pushValue(ctx, value, info->type));
  if (update.isException()) return JS_EXCEPTION;
  bool component = false;
  if (!array && !symbol) {
    JsValue current(ctx, JS_GetProperty(ctx, update.get(), atom));
    if (current.isException()) return JS_EXCEPTION;
    component = JS_IsNumber(current.get()) ||
                (info->type == X3DFieldType::SFImage && key == "array");
  }
  if (!component && !length && !index) {
    // A local JS property, not a field element.
    if (JS_SetProperty(ctx, snapshot, atom, JS_DupValue(ctx, assigned)) < 0) return JS_EXCEPTION;
    return JS_TRUE;
  }
  if (!sai->mayWrite(node.get())) {
    throwScriptError(ctx, "SFNode: directOutput=FALSE forbids writing '" + field + "'");
    return JS_EXCEPTION;
  }

  // An MF write is either `length` or an element index.
  if (multi && !length && !index) {
    throwScriptError(ctx, "SFNode: invalid field element '" + key + "'");
    return JS_EXCEPTION;
  }
  const uint32_t element = index.value_or(0);
  if (multi) {
    double extent = double(element) + 1;
    if (length && JS_ToFloat64(ctx, &extent, assigned) < 0) return JS_EXCEPTION;
    if (!(extent >= 0 && extent <= double(ScriptEngine::kMaxMFLength)) ||
        extent != std::floor(extent))
      return JS_ThrowRangeError(ctx, "SFNode: invalid MF field length");
    if (!fillFieldGap(ctx, update.get(), length ? int64_t(extent) : int64_t(element), info->type))
      return JS_EXCEPTION;
  } else if (array) {
    int64_t size = 0;
    if (JS_GetLength(ctx, update.get(), &size) < 0) return JS_EXCEPTION;
    if (element >= size) return JS_ThrowRangeError(ctx, "SFNode: matrix index out of range");
  }
  if (JS_SetProperty(ctx, update.get(), atom, JS_DupValue(ctx, assigned)) < 0) return JS_EXCEPTION;
  std::any updated = toValue(ctx, update.get(), info->type);
  if (JS_HasException(ctx)) return JS_EXCEPTION;
  try {
    sai->setField(node, info->x3dName, std::move(updated));
  } catch (const std::exception &e) {
    throwScriptError(ctx, std::string("SFNode: ") + e.what());
    return JS_EXCEPTION;
  }

  // An alias can read its own updates. Plain node.field reads still marshal a
  // new value from the committed scene.
  if (multi) {
    int64_t size = 0;
    if (JS_GetLength(ctx, update.get(), &size) < 0 || JS_SetLength(ctx, snapshot, size) < 0)
      return JS_EXCEPTION;
  }
  JSPropertyEnum *names = nullptr;
  uint32_t count = 0;
  if (JS_GetOwnPropertyNames(ctx, &names, &count, update.get(),
                             JS_GPN_STRING_MASK | JS_GPN_ENUM_ONLY) < 0)
    return JS_EXCEPTION;
  bool ok = true;
  for (uint32_t i = 0; ok && i < count; ++i) {
    JSValue v = JS_GetProperty(ctx, update.get(), names[i].atom);
    ok = !JS_IsException(v) && JS_SetProperty(ctx, snapshot, names[i].atom, v) >= 0;
  }
  JS_FreePropertyEnum(ctx, names, count);
  return ok ? JS_TRUE : JS_EXCEPTION;
}

// Wrap a field value in a Proxy whose set trap writes through to the node.
// The handle does not retain the scene node (ADR-0048).
JSValue wrapNodeField(JSContext *ctx, JSValueConst nodeHandle, JSValue value,
                      const char *field) {
  JsValue target(ctx, value);
  JsValue name(ctx, JS_NewString(ctx, field));
  if (name.isException()) return JS_EXCEPTION;
  JSValueConst data[2] = {nodeHandle, name.get()};
  JsValue handler(ctx, JS_NewObject(ctx));
  if (handler.isException()) return JS_EXCEPTION;
  JSValue set = JS_NewCFunctionData(ctx, node_field_set, 4, 0, 2, data);
  if (JS_IsException(set) || JS_SetPropertyStr(ctx, handler.get(), "set", set) < 0)
    return JS_EXCEPTION;
  return JS_NewProxy(ctx, target.get(), handler.get());
}

// A function every node has (browser::kNodeMethodsName), or undefined.
JSValue nodeMethod(JSContext *ctx, JSAtom name) {
  const JSValueConst methods = stateOf(ctx)->nodeMethods;
  return JS_IsObject(methods) ? JS_GetProperty(ctx, methods, name) : JS_UNDEFINED;
}

JSValue node_get_property(JSContext *ctx, JSValueConst obj, JSAtom atom,
                          JSValueConst /*receiver*/) {
  SaiContext *sai = saiOf(ctx);
  SFNode node = extractNode(ctx, obj);
  if (!sai) return JS_UNDEFINED;
  // A disposed node keeps its functions: they throw SAI_DISPOSED.
  if (!node) return nodeMethod(ctx, atom);
  const char *name = JS_AtomToCString(ctx, atom);
  if (!name) return JS_UNDEFINED;
  if (std::strcmp(name, "toString") == 0) {
    JS_FreeCString(ctx, name);
    return JS_NewCFunction(ctx, node_toString, "toString", 0);
  }
  JSValue out = JS_UNDEFINED;
  bool writable = false;
  try {
    if (auto info = sai->fieldInfo(*node, name); info && info->get) {
      out = pushValue(ctx, info->get(*node), info->type);
      writable = info->access == AccessType::InputOutput && info->x3dName == name &&
                 info->type != X3DFieldType::SFNode && node.get() != &sai->script();
    } else if (!info) {
      out = nodeMethod(ctx, atom);
    }
  } catch (const std::exception &) {
    out = JS_UNDEFINED;  // retired context: reads as undefined
  }
  if (writable && JS_IsObject(out)) out = wrapNodeField(ctx, obj, out, name);
  JS_FreeCString(ctx, name);
  return out;
}

// Throw `message` as the ISO/IEC 19777-1 6.4 exception object its SAI token
// names (BrowserServices.hpp saiErrorFor), else as a TypeError.
void throwScriptError(JSContext *ctx, const std::string &message) {
  if (const browser::SaiError *kind = browser::saiErrorFor(message)) {
    JsValue global(ctx, JS_GetGlobalObject(ctx));
    JsValue ctor(ctx, JS_GetPropertyStr(ctx, global.get(), kind->object));
    JsValue codes(ctx, JS_GetPropertyStr(ctx, global.get(), "X3DException"));
    if (JS_IsConstructor(ctx, ctor.get()) && JS_IsObject(codes.get())) {
      JsValue text(ctx, JS_NewString(ctx, message.c_str()));
      JsValue code(ctx, JS_GetPropertyStr(ctx, codes.get(), kind->code));
      JSValue args[2] = {text.get(), code.get()};
      JSValue error = JS_CallConstructor(ctx, ctor.get(), 2, args);
      if (!JS_IsException(error)) JS_Throw(ctx, error);
      return;
    }
  }
  JS_ThrowTypeError(ctx, "%s", message.c_str());
}

int node_set_property(JSContext *ctx, JSValueConst obj, JSAtom atom,
                      JSValueConst value, JSValueConst /*receiver*/,
                      int /*flags*/) {
  SaiContext *sai = saiOf(ctx);
  SFNode node = extractNode(ctx, obj);
  if (!sai || !node) {
    throwScriptError(ctx, "SFNode: DISPOSED node");
    return -1;
  }
  const char *name = JS_AtomToCString(ctx, atom);
  if (!name) return -1;
  int rc = 1;
  try {
    auto info = sai->fieldInfo(*node, name);
    if (!info) {
      throwScriptError(ctx, std::string("SFNode: INVALID_FIELD '") + name + "' on " +
                                node->nodeTypeName());
      rc = -1;
    } else if (info->access != AccessType::InputOnly &&
               info->access != AccessType::InputOutput) {
      throwScriptError(ctx, std::string("SFNode: INVALID_ACCESS_TYPE: field '") + name +
                                "' is not writable at run time");
      rc = -1;
    } else {
      std::any boxed = toValue(ctx, value, info->type);
      if (JS_HasException(ctx)) {
        rc = -1;
      } else {
        sai->setField(node, info->x3dName, std::move(boxed));
      }
    }
  } catch (const std::exception &e) {
    throwScriptError(ctx, std::string("SFNode: ") + e.what());
    rc = -1;
  }
  JS_FreeCString(ctx, name);
  return rc;
}

JSClassExoticMethods *nodeExoticMethods() {
  static JSClassExoticMethods m = [] {
    JSClassExoticMethods e{};
    e.get_property = node_get_property;
    e.set_property = node_set_property;
    return e;
  }();
  return &m;
}

// Browser.createX3DFromString / createVrmlFromString (text). Returns the new
// root nodes as an MFNode array that also carries itself as `rootNodes`.
JSValue browser_createFromString(JSContext *ctx, JSValueConst, int argc,
                                 JSValueConst *argv) {
  SaiContext *sai = saiOf(ctx);
  if (!sai || argc < 1) return JS_ThrowTypeError(ctx, "createX3DFromString: no text");
  size_t length = 0;
  const char *text = JS_ToCStringLen(ctx, &length, argv[0]);
  if (!text) return JS_EXCEPTION;
  JSValue result = JS_UNDEFINED;
  try {
    MFNode nodes = sai->createX3DFromString(std::string(text, length));
    result = pushValue(ctx, std::any(nodes), X3DFieldType::MFNode);
    if (JS_IsObject(result)) {
      // Non-enumerable, so the self reference stays out of JSON.stringify.
      if (JS_DefinePropertyValueStr(
              ctx, result, "rootNodes", JS_DupValue(ctx, result),
              JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) < 0) {
        JS_FreeValue(ctx, result);
        result = JS_EXCEPTION;
      }
    }
  } catch (const std::exception &e) {
    result = JS_ThrowTypeError(ctx, "createX3DFromString: %s", e.what());
  }
  JS_FreeCString(ctx, text);
  return result;
}

JSValue browser_deleteRoute(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
  return routeOp(ctx, argc, argv, "deleteRoute",
                 [](SaiContext &sai, X3DNode *from, const char *ff, X3DNode *to,
                    const char *tf) { sai.deleteRoute(from, ff, to, tf); });
}

// Browser[browser::kNativeName](name, ...args): the shared service table
// (BrowserServices.hpp), with arguments converted to the service's field types.
JSValue browser_call(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
  SaiContext *sai = saiOf(ctx);
  const char *name = argc > 0 ? JS_ToCString(ctx, argv[0]) : nullptr;
  const browser::Op *op = browser::findOp(name ? name : "");
  if (name) JS_FreeCString(ctx, name);
  if (!sai || !op) return JS_ThrowTypeError(ctx, "Browser: no such service");
  std::vector<std::any> args;
  for (std::size_t i = 0; i < op->args.size(); ++i) {
    const int at = static_cast<int>(i) + 1;
    args.push_back(toValue(ctx, at < argc ? argv[at] : JS_UNDEFINED, op->args[i]));
    if (JS_HasException(ctx)) return JS_EXCEPTION;
  }
  try {
    std::any result = op->call(*sai, args);
    return op->result ? pushValue(ctx, result, *op->result) : JS_UNDEFINED;
  } catch (const std::bad_alloc &) {
    throw;
  } catch (const std::exception &e) {
    return JS_ThrowTypeError(ctx, "%s: %s", op->name, e.what());
  }
}

// Define one Browser method. JS_SetPropertyStr consumes the function ref.
void defineBrowserMethod(JSContext *ctx, JSValue browser, const char *name,
                         JSCFunction *fn, int nargs) {
  JS_SetPropertyStr(ctx, browser, name, JS_NewCFunction(ctx, fn, name, nargs));
}

// Define a Browser accessor (getter) property backed by a C function, so it
// reads like a bare property (Browser.currentTime) exactly as Duktape exposes.
void defineBrowserGetter(JSContext *ctx, JSValue browser, const char *name,
                         JSCFunction *fn) {
  JSAtom atom = JS_NewAtom(ctx, name);
  JSValue getter = JS_NewCFunction2(ctx, fn, name, 0, JS_CFUNC_getter, 0);
  JS_DefinePropertyGetSet(ctx, browser, atom, getter, JS_UNDEFINED,
                          JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
  JS_FreeAtom(ctx, atom);
}

// The scripts every context starts with, compiled once per process. Compiling
// them costs some twenty times what loading the result does, and the source
// text each function would keep more than doubles its size. Scripts share the
// bytes, never an engine object: each runtime builds its own functions.
struct Prelude {
  std::vector<std::uint8_t> bytecode;

  // Compiles in a runtime of its own: no script's memory cap or budget applies.
  // Throws std::bad_alloc on failure; the sources are constants that compile.
  Prelude(const char *scriptName, const char *source) {
    const std::unique_ptr<JSRuntime, decltype(&JS_FreeRuntime)> rt(JS_NewRuntime(), &JS_FreeRuntime);
    if (!rt) throw std::bad_alloc();
    fitStackLimit(rt.get());
    const std::unique_ptr<JSContext, decltype(&JS_FreeContext)> ctx(JS_NewContext(rt.get()), &JS_FreeContext);
    if (!ctx) throw std::bad_alloc();
    const JsValue compiled(ctx.get(), JS_Eval(ctx.get(), source, std::strlen(source), scriptName,
                                              JS_EVAL_TYPE_GLOBAL | JS_EVAL_FLAG_COMPILE_ONLY));
    if (compiled.isException()) throw std::bad_alloc();
    std::size_t size = 0;
    std::uint8_t *bytes = JS_WriteObject(ctx.get(), &size, compiled.get(),
                                         JS_WRITE_OBJ_BYTECODE | JS_WRITE_OBJ_STRIP_SOURCE);
    if (!bytes) throw std::bad_alloc();
    const auto release = [&ctx](std::uint8_t *p) { js_free(ctx.get(), p); };
    const std::unique_ptr<std::uint8_t, decltype(release)> owned(bytes, release);
    bytecode.assign(bytes, bytes + size);
  }

  // Run it in `ctx` and return its value (owned), or JS_EXCEPTION.
  JSValue run(JSContext *ctx) const {
    const JSValue program = JS_ReadObject(ctx, bytecode.data(), bytecode.size(), JS_READ_OBJ_BYTECODE);
    return JS_IsException(program) ? program : JS_EvalFunction(ctx, program); // consumes program
  }
};

struct Preludes {
  Prelude date{"<date-shim>", detail::kDeterministicDateShim};
  Prelude fieldTypes{"<field-types>", kFieldTypesPrelude};
  Prelude browser{"<browser>", browser::kBrowserPrelude};
};

const Preludes &preludes() {
  static const Preludes compiled;
  return compiled;
}

// Deterministic Date: QuickJS-ng exposes no runtime clock hook, so route Date
// through the injected execution clock with a native callback + JS shim
// (DeterministicDate.hpp).
JSValue date_clock_ms(JSContext *ctx, JSValueConst, int, JSValueConst *) {
  SaiContext *sai = saiOf(ctx);
  return JS_NewFloat64(ctx, sai && sai->active() ? sai->currentTime() * 1000.0 : 0.0);
}

void installDeterministicDate(JSContext *ctx) {
  // Publish the callback as a transient global, evaluate the shim (which
  // captures it in a closure and rebinds Date), then remove the global again.
  JsValue global(ctx, JS_GetGlobalObject(ctx));
  JS_SetPropertyStr(ctx, global.get(), detail::kClockMsGlobal,
                    JS_NewCFunction(ctx, date_clock_ms, detail::kClockMsGlobal, 0));
  JsValue result(ctx, preludes().date.run(ctx));
  if (result.isException()) logException(ctx, "date shim");
  JSAtom atom = JS_NewAtom(ctx, detail::kClockMsGlobal);
  JS_DeleteProperty(ctx, global.get(), atom, 0);
  JS_FreeAtom(ctx, atom);
}

// Install the Browser global on a fresh context. The SaiContext is already
// stamped on the context opaque by load() before this runs.
void installBrowser(JSContext *ctx) {
  JsValue global(ctx, JS_GetGlobalObject(ctx));
  JSValue browser = JS_NewObject(ctx);

  defineBrowserGetter(ctx, browser, "currentTime", browser_getCurrentTime);
  defineBrowserGetter(ctx, browser, "currentFrameRate",
                      browser_getCurrentFrameRate);

  defineBrowserMethod(ctx, browser, "getName", browser_getName, 0);
  defineBrowserMethod(ctx, browser, "getVersion", browser_getVersion, 0);
  defineBrowserMethod(ctx, browser, "print", browser_print, 1);
  defineBrowserMethod(ctx, browser, "addRoute", browser_addRoute, 4);
  defineBrowserMethod(ctx, browser, "deleteRoute", browser_deleteRoute, 4);
  defineBrowserMethod(ctx, browser, "createX3DFromString",
                      browser_createFromString, 1);
  defineBrowserMethod(ctx, browser, "createVrmlFromString",
                      browser_createFromString, 1);
  defineBrowserMethod(ctx, browser, browser::kNativeName, browser_call, 1);

  JS_SetPropertyStr(ctx, global.get(), "Browser", browser);  // consumes browser
}

// Field-type constructors and prototypes (19777-1 clause 7). Returns false if
// the prelude itself failed (out of memory under a tight cap).
bool installFieldTypes(JSContext *ctx) {
  JSValue protos = preludes().fieldTypes.run(ctx);
  if (JS_IsException(protos)) {
    logException(ctx, "field types");
    return false;
  }
  auto &state = *stateOf(ctx);
  state.protos = protos;  // owned; freed with the context
  {
    JsValue plain(ctx, JS_NewObject(ctx));
    state.objectProto = JS_GetPrototype(ctx, plain.get());
  }
  for (std::size_t i = 0; i < kComponentNames.size(); ++i)
    state.components[i] = JS_NewAtom(ctx, kComponentNames[i]);
  if (JS_HasException(ctx)) {
    logException(ctx, "field types");
    return false;
  }
  return true;
}

} // namespace

// Arms the call budget for the duration of one public entry point.
namespace {
class ArmDeadline {
public:
  ArmDeadline(bool &armed, std::chrono::steady_clock::time_point &deadline,
              std::chrono::milliseconds budget)
      : armed_(budget.count() > 0 && !armed ? &armed : nullptr) {
    // A call entered while another is running (a scene edit that drained the
    // cascade into this script) stays under the outer call's deadline.
    if (!armed_) return;
    deadline = std::chrono::steady_clock::now() + budget;
    *armed_ = true;
  }
  ~ArmDeadline() {
    if (armed_) *armed_ = false;
  }
  ArmDeadline(const ArmDeadline &) = delete;
  ArmDeadline &operator=(const ArmDeadline &) = delete;

private:
  bool *armed_;
};

// Output author fields (outputOnly and inputOutput) become global accessors
// that remember an assignment and its place among the callback's assignments.
// §29.2.4: an event is generated when the script assigns an outputOnly field. A
// plain global stays defined after its first assignment, so readback could not
// otherwise tell a fresh assignment (always an event) from a value left from an
// earlier call (an event only if changed in place).
void installOutputFields(JSContext *ctx, X3DNode &scriptNode, SaiContext &sai) {
  JsValue global(ctx, JS_GetGlobalObject(ctx));
  JSValue slots = JS_NewObject(ctx);
  const auto fields = sai.context().authorFields().authorFieldList(scriptNode);
  stateOf(ctx)->writes.enroll(*fields);
  for (std::size_t i = 0; i < fields->size(); ++i) {
    const FieldInfo &info = (*fields)[i];
    const bool outputOnly = info.access == AccessType::OutputOnly;
    if (!outputOnly && info.access != AccessType::InputOutput) continue;
    JSValue slot = JS_NewObject(ctx);
    JS_SetPropertyStr(ctx, slot, "assigned", JS_FALSE);
    // Until the script assigns it, an outputOnly field reads as its type's
    // default, so `out[0] = x` or `out.multiply(...)` work on a fresh one. An
    // inputOutput field gets its value at initialize (seedAuthorGlobals).
    if (outputOnly)
      if (std::any v = fieldTypeDefault(info.type); v.has_value())
        if (JSValue value = pushValue(ctx, v, info.type); !JS_IsException(value))
          JS_SetPropertyStr(ctx, slot, "v", value);
    JSValue data[2] = {slot, JS_NewInt32(ctx, static_cast<std::int32_t>(i))};
    JSValue getter = JS_NewCFunctionData(ctx, outputFieldGet, 0, 0, 2, data);
    JSValue setter = JS_NewCFunctionData(ctx, outputFieldSet, 1, 0, 2, data);
    JSAtom name = JS_NewAtom(ctx, info.x3dName.c_str());
    JS_DefinePropertyGetSet(ctx, global.get(), name, getter, setter,
                            JS_PROP_ENUMERABLE | JS_PROP_CONFIGURABLE);
    JS_FreeAtom(ctx, name);
    JS_SetPropertyStr(ctx, slots, info.x3dName.c_str(), slot);  // consumes slot
  }
  stateOf(ctx)->slots = slots;  // owned; freed with the context
}

// Install the script's globals in a fresh context.
// False (after logging) on any failure; the caller frees the context.
bool installInto(JSContext *ctx, X3DNode &scriptNode, SaiContext &sai, CtxState &state) {
  // Thread the SaiContext to Browser callbacks (1 context : 1 script).
  state.sai = &sai;
  JS_SetContextOpaque(ctx, &state);
  installBrowser(ctx);
  installDeterministicDate(ctx);
  if (!installFieldTypes(ctx)) return false;
  // Browser members built on the shared service table (clause 6).
  {
    JsValue prelude(ctx, preludes().browser.run(ctx));
    if (prelude.isException()) {
      logException(ctx, "browser services");
      return false;
    }
    JsValue global(ctx, JS_GetGlobalObject(ctx));
    JsValue browser(ctx, JS_GetPropertyStr(ctx, global.get(), "Browser"));
    state.nodeMethods = JS_GetPropertyStr(ctx, browser.get(), browser::kNodeMethodsName);
    const JSAtom name = JS_NewAtom(ctx, browser::kNodeMethodsName);
    JS_DeleteProperty(ctx, browser.get(), name, 0);
    JS_FreeAtom(ctx, name);
  }
#ifdef X3D_MFVEC3F_BENCH
  if (!installPackedOutput(ctx, state)) return false;
#endif
  installOutputFields(ctx, scriptNode, sai);
  if (JS_HasException(ctx)) {
    logException(ctx, "output fields");
    return false;
  }
  return true;
}

// Evaluate the source to define global functions (initialize/handlers/...).
// False (after logging) on an error; the caller frees the context.
bool evalSource(JSContext *ctx, const std::string &source) {
  JsValue result(ctx, JS_Eval(ctx, source.c_str(), source.size(),
                              "<script>", JS_EVAL_TYPE_GLOBAL));
  if (result.isException()) {
    logException(ctx, "eval");
    return false;
  }
  return true;
}
} // namespace

// Construction / destruction.

QuickJsBackend::QuickJsBackend() : impl_(std::make_unique<Impl>()) {}
QuickJsBackend::~QuickJsBackend() = default;

// load(): create a JSContext, install Browser, eval the source, mint a handle.

std::string QuickJsBackend::syntaxError(std::string_view source) {
  // A runtime of its own under the same memory limit; compiling runs no code.
  Impl::Budget budget;
  NodeClass nodes;
  JSRuntime *rt = Impl::newRuntime(budget, nodes, memoryLimit(), memoryTotal());
  if (!rt) throw std::bad_alloc();
  JSContext *ctx = JS_NewContext(rt);
  if (!ctx) {
    JS_FreeRuntime(rt);
    throw std::bad_alloc();
  }
  std::string error;
  {
    const std::string text(source); // JS_Eval reads up to a terminating NUL
    JsValue compiled(ctx, JS_Eval(ctx, text.c_str(), text.size(), "<script>",
                                  JS_EVAL_TYPE_GLOBAL | JS_EVAL_FLAG_COMPILE_ONLY));
    if (compiled.isException()) {
      JsValue exc(ctx, JS_GetException(ctx));
      const char *str = JS_ToCString(ctx, exc.get());
      error = str ? str : "<unprintable>";
      if (str) JS_FreeCString(ctx, str);
    }
  }
  JS_FreeContext(ctx);
  JS_FreeRuntime(rt);
  return error;
}

ScriptHandle QuickJsBackend::load(X3DNode &scriptNode,
                                  const std::string &source, SaiContext &sai) {
  preludes(); // may throw: before there is a runtime to free
  auto budget = std::make_unique<Impl::Budget>();
  auto nodes = std::make_unique<NodeClass>();
  JSRuntime *rt = Impl::newRuntime(*budget, *nodes, memoryLimit(), memoryTotal());
  if (!rt) return kInvalidScriptHandle;
  JSContext *ctx = JS_NewContext(rt);
  if (!ctx) {
    JS_FreeRuntime(rt);
    return kInvalidScriptHandle;
  }
  Impl::Entry entry{rt, ctx, &scriptNode, &sai, std::move(budget),
                    std::make_unique<CtxState>(), std::move(nodes), {}};
  bool ok = installInto(ctx, scriptNode, sai, *entry.state);
  if (ok) {
    // The script's top level gets a budget of its own. The setup above is not
    // the script's work, so a slow machine cannot fail the load there.
    // Scoped so the deadline is disarmed before a failed load frees the entry.
    ArmDeadline armed(entry.budget->armed, entry.budget->deadline,
                      callBudget());
    ok = evalSource(ctx, source);
  }
  if (!ok) {
    Impl::freeEntry(entry);
    return kInvalidScriptHandle;
  }
  ScriptHandle handle = impl_->nextHandle++;
  impl_->entries.emplace(handle, std::move(entry));
  return handle;
}

void QuickJsBackend::initialize(ScriptHandle handle) {
  Impl::Entry *e = impl_->entryFor(handle);
  if (!e) return;
  ArmDeadline armed(e->budget->armed, e->budget->deadline, callBudget());
  // Seed initializeOnly/inputOutput author defaults before initialize() runs.
  impl_->seedAuthorGlobals(*e);
  impl_->callGlobalNoArgs(*e, "initialize");
  // initialize() may write outputOnly/inputOutput author fields (§29.2.3) —
  // read them back (timestamp 0 = scene start).
  impl_->readbackAuthorGlobals(*e);
}

void QuickJsBackend::shutdown(ScriptHandle handle) {
  Impl::Entry *e = impl_->entryFor(handle);
  if (!e) return;
  {
    ArmDeadline armed(e->budget->armed, e->budget->deadline, callBudget());
    impl_->callGlobalNoArgs(*e, "shutdown");
  }
  // Disarmed above: the budget is freed with the entry.
  Impl::freeEntry(*e);
  impl_->entries.erase(handle);
}

void QuickJsBackend::retire(ScriptHandle handle) {
  Impl::Entry *e = impl_->entryFor(handle);
  if (!e) return;
  {
    ArmDeadline armed(e->budget->armed, e->budget->deadline, callBudget());
    impl_->callGlobalNoArgs(*e, "shutdown");
    // §29.2.3: outputs written by shutdown() are sent like any handler's.
    impl_->readbackAuthorGlobals(*e);
  }
  Impl::freeEntry(*e);
  impl_->entries.erase(handle);
}

void QuickJsBackend::prepareEvents(ScriptHandle handle, double now) {
  Impl::Entry *e = impl_->entryFor(handle);
  if (!e) return;
  ArmDeadline armed(e->budget->armed, e->budget->deadline, callBudget());
  impl_->callGlobal<1>(*e, Impl::cachedAtom(e->ctx, e->prepareEvents, "prepareEvents"), "prepareEvents",
                       [now](JSContext *c) { return std::array{JS_NewFloat64(c, now)}; });
  // §29.2.5: prepareEvents may generate events — read author outputs back.
  impl_->readbackAuthorGlobals(*e);
}

void QuickJsBackend::invoke(ScriptHandle handle, const std::string &eventName,
                            const std::any &value, X3DFieldType type,
                            double timestamp) {
  Impl::Entry *e = impl_->entryFor(handle);
  if (!e) return;
  ArmDeadline armed(e->budget->armed, e->budget->deadline, callBudget());
  impl_->callGlobal<2>(*e, eventName.c_str(), [&](JSContext *c) {
    return std::array{pushValue(c, value, type),       // arg 0: the field value
                      JS_NewFloat64(c, timestamp)};    // arg 1: the timestamp
  });
  // Read any author outputOnly/inputOutput field the handler wrote and
  // emit it into the cascade carrying the triggering timestamp.
  impl_->readbackAuthorGlobals(*e);
}

void QuickJsBackend::eventsProcessed(ScriptHandle handle, double /*timestamp*/) {
  Impl::Entry *e = impl_->entryFor(handle);
  if (!e) return;
  ArmDeadline armed(e->budget->armed, e->budget->deadline, callBudget());
  impl_->callGlobal<0>(*e, Impl::cachedAtom(e->ctx, e->eventsProcessed, "eventsProcessed"),
                       "eventsProcessed", [](JSContext *) { return std::array<JSValue, 0>{}; });
  // §29.2.4: events from eventsProcessed() enter the cascade with the timestamp
  // of the last event processed — read author outputs back.
  impl_->readbackAuthorGlobals(*e);
}

// updateField(): an inputOutput author field was written from outside the
// script -- refresh its JS global (ScriptEngine::updateField).

void QuickJsBackend::updateField(ScriptHandle handle, const std::string &name,
                                 const std::any &value, X3DFieldType type) {
  Impl::Entry *e = impl_->entryFor(handle);
  if (!e || !value.has_value()) return;
  ArmDeadline armed(e->budget->armed, e->budget->deadline, callBudget());
  e->unread = true;  // the global may be the script's own accessor
  const FieldWriteOrder::Pause pause(e->state->writes);
  impl_->setGlobal(e->ctx, name.c_str(), pushValue(e->ctx, value, type));
  // The script may have made this global a throwing setter.
  if (JS_HasException(e->ctx))
    logException(e->ctx, ("update of '" + name + "'").c_str());
}

} // namespace x3d::runtime
