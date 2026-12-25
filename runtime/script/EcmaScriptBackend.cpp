// Duktape ScriptEngine implementation. See ADR-0022.
#include "EcmaScriptBackend.hpp"
#include "EcmaScriptMarshal.hpp"

#include "BrowserServices.hpp"   // Browser services shared with QuickJS
#include "FieldTypesPrelude.hpp" // SF*/MF* constructors and prototypes
#include "ProtoNameMaps.hpp" // field type names for MF element defaults
#include "DynamicField.hpp" // author-field store
#include "SaiContext.hpp"   // post author outputs into the cascade
#include "x3d/nodes/X3DNode.hpp"      // SFNode wrapping (X3DNode*)
#include "x3d/core/X3Dtypes.hpp"     // SF*/MF* concrete C++ types

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <new>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>

using namespace x3d::core;

namespace x3d::runtime {

namespace {

// Hidden Duktape property key. A key starting with the \xff byte is a hidden
// symbol: ECMAScript code can neither read, enumerate nor create it.
constexpr const char *kNodeIdKey = "\xff" "x3dNodeId";  // SFNode handle id
constexpr const char *kStashSaiKey = "sai";  // global-stash slot: SaiContext*
// global-stash slot: field-type name -> prototype (FieldTypesPrelude.hpp)
constexpr const char *kStashProtosKey = "fieldProtos";
constexpr const char *kOutputFieldKey = "\xff" "x3dOutputField";
constexpr const char *kAssignedKey = "\xff" "x3dAssignedKey";
constexpr const char *kFieldIndexKey = "\xff" "x3dFieldIndex"; // place in the field list

std::string outputFieldValueKey(const std::string &name) {
  return "\xff" "x3dOutputField:" + name;
}

duk_ret_t outputFieldGet(duk_context *ctx) {
  duk_push_this(ctx);
  duk_push_current_function(ctx);
  duk_get_prop_string(ctx, -1, kOutputFieldKey);
  duk_get_prop(ctx, -3);
  return 1;
}

duk_ret_t outputFieldSet(duk_context *ctx) {
  duk_push_this(ctx);
  duk_push_current_function(ctx);
  duk_get_prop_string(ctx, -1, kOutputFieldKey);
  duk_dup(ctx, 0);
  duk_put_prop(ctx, -4);
  duk_get_prop_string(ctx, -1, kAssignedKey);
  duk_push_true(ctx);
  duk_put_prop(ctx, -4);
  duk_get_prop_string(ctx, -1, kFieldIndexKey);
  duk_memory_functions memory;
  duk_get_memory_functions(ctx, &memory);
  static_cast<ecmascript::HeapState *>(memory.udata)->writes.wrote(duk_get_uint(ctx, -1));
  return 0;
}

// SFNode <-> JS opaque handle object.
// A non-null node becomes a JS object carrying its NodeHandleTable id in a
// hidden property; a null node becomes JS null. extractNode resolves the id
// through this script's table to the node's owning shared_ptr, or null if the
// id is unknown or the node is gone (see NodeHandleTable.hpp). The SaiContext
// that owns the table lives in the global stash, which scripts cannot reach.

SaiContext *stashedSai(duk_context *ctx) {
  duk_push_global_stash(ctx);
  duk_get_prop_string(ctx, -1, kStashSaiKey);
  void *p = duk_get_pointer(ctx, -1);
  duk_pop_2(ctx);
  return static_cast<SaiContext *>(p);
}

// Active-clock bridge. Duktape's DUK_USE_DATE_GET_NOW hook (duk_config.h)
// calls x3d_duktape_date_now_ms() below, which reads this thread's current
// SaiContext so Date.now()/new Date()/Date() see the injected execution clock.
// The pointer is set for the duration of every engine entry that can run
// script: protectedRun (below) and the top-level source eval in load().

thread_local SaiContext *t_activeSai = nullptr;

class ScopedActiveSai {
public:
  explicit ScopedActiveSai(SaiContext *sai) : prev_(t_activeSai) {
    t_activeSai = sai;
  }
  ~ScopedActiveSai() { t_activeSai = prev_; }
  ScopedActiveSai(const ScopedActiveSai &) = delete;
  ScopedActiveSai &operator=(const ScopedActiveSai &) = delete;

private:
  SaiContext *prev_;
};

// Proxy traps giving a node handle its fields as properties (defined below).
duk_ret_t node_get(duk_context *ctx);
duk_ret_t node_set(duk_context *ctx);
constexpr const char *kStashNodeHandlerKey = "nodeHandler";
constexpr const char *kStashNodesKey = "nodes";       // handle id -> Proxy
constexpr const char *kStashNodeSweepKey = "nodeSweep"; // id that starts a sweep

// With the handle table at the stack top: drop the handles of dead nodes once
// as many ids were issued as handles were alive after the last sweep.
void sweepNodes(duk_context *ctx, const NodeHandleTable &handles, NodeHandleTable::Id newest) {
  constexpr duk_uint_t kMinSweep = 256;
  duk_push_global_stash(ctx);
  duk_get_prop_string(ctx, -1, kStashNodeSweepKey);
  const bool due = newest >= duk_get_uint_default(ctx, -1, kMinSweep);
  duk_pop(ctx); // [table stash]
  if (due) {
    duk_uint_t live = 0;
    duk_enum(ctx, -2, DUK_ENUM_OWN_PROPERTIES_ONLY);
    while (duk_next(ctx, -1, 0)) {
      if (handles.alive(static_cast<NodeHandleTable::Id>(duk_to_uint(ctx, -1)))) {
        ++live;
        duk_pop(ctx);
      } else {
        duk_del_prop(ctx, -4); // consumes the key: [table stash enum]
      }
    }
    duk_pop(ctx);
    duk_push_uint(ctx, newest + std::max(live, kMinSweep));
    duk_put_prop_string(ctx, -2, kStashNodeSweepKey);
  }
  duk_pop(ctx);
}

// The handle is a Proxy over an object holding the hidden id. Duktape passes
// hidden-symbol keys straight to the target, so the id stays unreachable from
// script and extractNode reads it through the Proxy unchanged. A node keeps one
// Proxy while it lives, so `==` compares nodes.
void pushNode(duk_context *ctx, const SFNode &node) {
  SaiContext *sai = stashedSai(ctx);
  if (!node || !sai || !sai->active()) {
    duk_push_null(ctx);
    return;
  }
  const NodeHandleTable::Id id = sai->nodeHandles().intern(node);
  duk_push_global_stash(ctx);
  if (!duk_get_prop_string(ctx, -1, kStashNodesKey)) {
    duk_pop(ctx);
    duk_push_object(ctx);
    duk_dup(ctx, -1);
    duk_put_prop_string(ctx, -3, kStashNodesKey);
  }
  duk_remove(ctx, -2); // drop the stash: [table]
  if (duk_get_prop_index(ctx, -1, id)) {
    duk_remove(ctx, -2);
    return;
  }
  duk_pop(ctx);
  sweepNodes(ctx, sai->nodeHandles(), id);
  duk_push_object(ctx);
  duk_push_uint(ctx, id);
  duk_put_prop_string(ctx, -2, kNodeIdKey);
  // One shared handler per context, kept in the global stash.
  duk_push_global_stash(ctx);
  if (!duk_get_prop_string(ctx, -1, kStashNodeHandlerKey)) {
    duk_pop(ctx);
    duk_push_object(ctx);
    duk_push_c_function(ctx, node_get, 3);
    duk_put_prop_string(ctx, -2, "get");
    duk_push_c_function(ctx, node_set, 4);
    duk_put_prop_string(ctx, -2, "set");
    duk_dup(ctx, -1);
    duk_put_prop_string(ctx, -3, kStashNodeHandlerKey);
  }
  duk_remove(ctx, -2);   // drop the stash: [table target handler]
  duk_push_proxy(ctx, 0);
  duk_dup(ctx, -1);
  duk_put_prop_index(ctx, -3, id);
  duk_remove(ctx, -2);
}

// Resolve the JS node-handle object (or null) at index idx.
SFNode extractNode(duk_context *ctx, duk_idx_t idx) {
  if (!duk_is_object(ctx, idx)) return nullptr;
  SaiContext *sai = stashedSai(ctx);
  if (!sai || !sai->active()) return nullptr;
  if (!duk_get_prop_string(ctx, idx, kNodeIdKey)) {
    duk_pop(ctx);
    return nullptr;
  }
  const duk_uint_t id = duk_is_number(ctx, -1) ? duk_get_uint(ctx, -1) : 0;
  duk_pop(ctx);
  return sai->nodeHandles().resolve(static_cast<NodeHandleTable::Id>(id));
}

// Call budget. Duktape polls DUK_USE_EXEC_TIMEOUT_CHECK (duk_config.h) while
// running bytecode; once the armed deadline has passed it raises a RangeError
// and keeps raising it until the deadline is disarmed, so a script cannot catch
// its way past the limit. ArmDeadline arms it for the duration of one public
// entry point (see ScriptEngine::setCallBudget).

// Memory limit. Each script's heap allocates through these, with its HeapState
// as udata. Every block carries a header holding its size, so the running total
// stays exact across realloc/free. Past the limit an allocation returns null;
// Duktape then collects garbage, retries, and finally raises an out-of-memory
// error, which protectedRun contains like any other script error.

constexpr std::size_t kAllocHeader = alignof(std::max_align_t);
static_assert(kAllocHeader >= sizeof(std::size_t));

// Past the script's own cap, or the engine's total over all its scripts.
bool overLimit(const ecmascript::HeapState &h, std::size_t growth) {
  if (h.total && !h.total->fits(growth)) return true;
  return h.limit != 0 && (h.used > h.limit || growth > h.limit - h.used);
}

void charge(ecmascript::HeapState &h, std::size_t add, std::size_t sub) {
  h.used = h.used - sub + add;
  if (h.total) h.total->used = h.total->used - sub + add;
}

void *heapAlloc(void *udata, duk_size_t size) {
  auto &h = *static_cast<ecmascript::HeapState *>(udata);
  if (overLimit(h, size)) return nullptr;
  auto *base = static_cast<unsigned char *>(std::malloc(kAllocHeader + size));
  if (!base) return nullptr;
  const std::size_t n = size;
  std::memcpy(base, &n, sizeof n);
  charge(h, n, 0);
  return base + kAllocHeader;
}

void heapFree(void *udata, void *ptr) {
  if (!ptr) return;
  auto &h = *static_cast<ecmascript::HeapState *>(udata);
  unsigned char *base = static_cast<unsigned char *>(ptr) - kAllocHeader;
  std::size_t n = 0;
  std::memcpy(&n, base, sizeof n);
  charge(h, 0, n);
  std::free(base);
}

void *heapRealloc(void *udata, void *ptr, duk_size_t size) {
  if (!ptr) return heapAlloc(udata, size);
  if (size == 0) {
    heapFree(udata, ptr);
    return nullptr;
  }
  auto &h = *static_cast<ecmascript::HeapState *>(udata);
  unsigned char *base = static_cast<unsigned char *>(ptr) - kAllocHeader;
  std::size_t old = 0;
  std::memcpy(&old, base, sizeof old);
  const std::size_t n = size;
  if (n > old && overLimit(h, n - old)) return nullptr;
  auto *grown =
      static_cast<unsigned char *>(std::realloc(base, kAllocHeader + n));
  if (!grown) return nullptr;
  std::memcpy(grown, &n, sizeof n);
  charge(h, n, old);
  return grown + kAllocHeader;
}

class ArmDeadline {
public:
  ArmDeadline(ecmascript::CallDeadline *d,
              std::chrono::milliseconds budget)
      : d_(budget.count() > 0 && d && !d->armed ? d : nullptr) {
    // A call entered while another is running (a scene edit that drained the
    // cascade into this script) stays under the outer call's deadline.
    if (!d_) return;
    d_->at = std::chrono::steady_clock::now() + budget;
    d_->armed = true;
  }
  ~ArmDeadline() {
    if (d_) d_->armed = false;
  }
  ArmDeadline(const ArmDeadline &) = delete;
  ArmDeadline &operator=(const ArmDeadline &) = delete;

private:
  ecmascript::CallDeadline *d_;
};

// Protected entry into the engine.
//
// Much of what the backend does can run script code: reading a global can hit a
// script-defined accessor, JSON-encoding a value calls toJSON, reading a
// structured value or an array can hit getters or Proxy traps. A script error
// there is raised outside any handler's pcall. With no catchpoint Duktape calls
// its fatal handler, which aborts the host process, so any document with a
// Script could crash the embedder.
//
// Every engine entry therefore runs under duk_safe_call. Duktape is compiled
// with DUK_USE_CPP_EXCEPTIONS (duk_config.h), so the error unwinds the C++
// frames inside `fn` as an exception, with destructors run, and lands here.
// On failure the error goes to the script's SaiContext log (print output,
// capped at its logBytes), the value stack is restored to its entry
// height, and false is returned.

// The error on the stack top as text. Past the deadline every call into Duktape
// throws, Error.prototype.toString included, so the timeout is named here.
std::string errorText(duk_context *ctx) {
  duk_memory_functions memory;
  duk_get_memory_functions(ctx, &memory);
  if (x3d_duk_exec_timeout_check(memory.udata)) return "RangeError: execution timeout";
  return duk_safe_to_string(ctx, -1);
}

template <typename Fn>
bool protectedRun(duk_context *ctx, const std::string &what, Fn fn) {
  ScopedActiveSai active(stashedSai(ctx));
  const duk_int_t rc = duk_safe_call(
      ctx,
      [](duk_context *c, void *udata) -> duk_ret_t {
        (*static_cast<Fn *>(udata))(c);
        return 0;
      },
      &fn, 0 /*nargs*/, 1 /*nrets: undefined, or the error*/);
  if (rc != DUK_EXEC_SUCCESS)
    if (SaiContext *sai = stashedSai(ctx))
      sai->printError(what + " error: " + errorText(ctx) + "\n");
  duk_pop(ctx);
  return rc == DUK_EXEC_SUCCESS;
}

// Call the script's global function `name` with the `nargs` values pushArgs
// pushes, under protectedRun. The lookup is protected too: a script can make
// the global itself a throwing accessor. A missing or non-callable global is a
// no-op. Returns true if script code ran: the function, even if it threw, or a
// throwing accessor.
template <typename PushArgs>
bool callGlobal(duk_context *ctx, const std::string &what, const char *name,
                duk_idx_t nargs, PushArgs pushArgs) {
  bool called = false;
  const bool returned = protectedRun(ctx, what, [&](duk_context *c) {
    duk_get_global_string(c, name);
    if (!duk_is_callable(c, -1)) return;
    called = true;
    pushArgs(c);
    duk_call(c, nargs);
  });
  return called || !returned;
}

// Structured-SF helpers (named numeric properties).

void putNumberProp(duk_context *ctx, const char *name, double v) {
  duk_push_number(ctx, v);
  duk_put_prop_string(ctx, -2, name);
}

double getNumberProp(duk_context *ctx, duk_idx_t objIdx, const char *name) {
  duk_get_prop_string(ctx, objIdx, name);
  const double v = duk_get_number_default(ctx, -1, 0.0);
  duk_pop(ctx);
  return v;
}

// Look up the prototype in the prelude's private table, independent of the
// script's global constructor. Leave it on the stack if it exists.
bool pushFieldPrototype(duk_context *c, const char *type) {
  duk_push_global_stash(c);
  duk_get_prop_string(c, -1, kStashProtosKey);
  if (duk_is_object(c, -1)) {
    duk_get_prop_string(c, -1, type);
    if (duk_is_object(c, -1)) {
      duk_replace(c, -3);
      duk_pop(c);
      return true;
    }
    duk_pop(c);
  }
  duk_pop_2(c);
  return false;
}

void adopt(duk_context *c, const char *type) {
  if (pushFieldPrototype(c, type)) duk_set_prototype(c, -2);
}

// Single-SF pushers (used directly and as MF element pushers).

void pushSFVec2f(duk_context *c, const SFVec2f &v) {
  duk_push_object(c); putNumberProp(c, "x", v.x); putNumberProp(c, "y", v.y);
  adopt(c, "SFVec2f");
}
void pushSFVec2d(duk_context *c, const SFVec2d &v) {
  duk_push_object(c); putNumberProp(c, "x", v.x); putNumberProp(c, "y", v.y);
  adopt(c, "SFVec2d");
}
void pushSFVec3fObject(duk_context *c, const SFVec3f &v) {
  duk_push_object(c); putNumberProp(c, "x", v.x); putNumberProp(c, "y", v.y);
  putNumberProp(c, "z", v.z);
}
void pushSFVec3f(duk_context *c, const SFVec3f &v) {
  pushSFVec3fObject(c, v);
  adopt(c, "SFVec3f");
}
void pushSFVec3d(duk_context *c, const SFVec3d &v) {
  duk_push_object(c); putNumberProp(c, "x", v.x); putNumberProp(c, "y", v.y);
  putNumberProp(c, "z", v.z);
  adopt(c, "SFVec3d");
}
void pushSFVec4f(duk_context *c, const SFVec4f &v) {
  duk_push_object(c); putNumberProp(c, "x", v.x); putNumberProp(c, "y", v.y);
  putNumberProp(c, "z", v.z); putNumberProp(c, "w", v.w);
  adopt(c, "SFVec4f");
}
void pushSFVec4d(duk_context *c, const SFVec4d &v) {
  duk_push_object(c); putNumberProp(c, "x", v.x); putNumberProp(c, "y", v.y);
  putNumberProp(c, "z", v.z); putNumberProp(c, "w", v.w);
  adopt(c, "SFVec4d");
}
void pushSFQuaternion(duk_context *c, const SFQuaternion &v) {
  duk_push_object(c); putNumberProp(c, "x", v.x); putNumberProp(c, "y", v.y);
  putNumberProp(c, "z", v.z); putNumberProp(c, "w", v.w);
  adopt(c, "SFQuaternion");
}
void pushSFColor(duk_context *c, const SFColor &v) {
  duk_push_object(c); putNumberProp(c, "r", v.r); putNumberProp(c, "g", v.g);
  putNumberProp(c, "b", v.b);
  adopt(c, "SFColor");
}
void pushSFColorRGBA(duk_context *c, const SFColorRGBA &v) {
  duk_push_object(c); putNumberProp(c, "r", v.r); putNumberProp(c, "g", v.g);
  putNumberProp(c, "b", v.b); putNumberProp(c, "a", v.a);
  adopt(c, "SFColorRGBA");
}
void pushSFRotation(duk_context *c, const SFRotation &v) {
  duk_push_object(c); putNumberProp(c, "x", v.x); putNumberProp(c, "y", v.y);
  putNumberProp(c, "z", v.z); putNumberProp(c, "angle", v.angle);
  adopt(c, "SFRotation");
}

// Single-SF poppers.

SFVec2f toSFVec2f(duk_context *c, duk_idx_t i) {
  return {(float)getNumberProp(c, i, "x"), (float)getNumberProp(c, i, "y")};
}
SFVec2d toSFVec2d(duk_context *c, duk_idx_t i) {
  return {getNumberProp(c, i, "x"), getNumberProp(c, i, "y")};
}
SFVec3f toSFVec3f(duk_context *c, duk_idx_t i) {
  return {(float)getNumberProp(c, i, "x"), (float)getNumberProp(c, i, "y"),
          (float)getNumberProp(c, i, "z")};
}
SFVec3d toSFVec3d(duk_context *c, duk_idx_t i) {
  return {getNumberProp(c, i, "x"), getNumberProp(c, i, "y"),
          getNumberProp(c, i, "z")};
}
SFVec4f toSFVec4f(duk_context *c, duk_idx_t i) {
  return {(float)getNumberProp(c, i, "x"), (float)getNumberProp(c, i, "y"),
          (float)getNumberProp(c, i, "z"), (float)getNumberProp(c, i, "w")};
}
SFVec4d toSFVec4d(duk_context *c, duk_idx_t i) {
  return {getNumberProp(c, i, "x"), getNumberProp(c, i, "y"),
          getNumberProp(c, i, "z"), getNumberProp(c, i, "w")};
}
SFQuaternion toSFQuaternion(duk_context *c, duk_idx_t i) {
  return {getNumberProp(c, i, "x"), getNumberProp(c, i, "y"),
          getNumberProp(c, i, "z"), getNumberProp(c, i, "w")};
}
SFColor toSFColor(duk_context *c, duk_idx_t i) {
  return {(float)getNumberProp(c, i, "r"), (float)getNumberProp(c, i, "g"),
          (float)getNumberProp(c, i, "b")};
}
SFColorRGBA toSFColorRGBA(duk_context *c, duk_idx_t i) {
  return {(float)getNumberProp(c, i, "r"), (float)getNumberProp(c, i, "g"),
          (float)getNumberProp(c, i, "b"), (float)getNumberProp(c, i, "a")};
}
SFRotation toSFRotation(duk_context *c, duk_idx_t i) {
  return {(float)getNumberProp(c, i, "x"), (float)getNumberProp(c, i, "y"),
          (float)getNumberProp(c, i, "z"), (float)getNumberProp(c, i, "angle")};
}

// Generic MF push/pop via element functors.

template <typename Vec, typename PushElem>
void pushMF(duk_context *c, const char *type, const Vec &v, PushElem pushElem) {
  duk_push_array(c);
  for (std::size_t i = 0; i < v.size(); ++i) {
    pushElem(c, v[i]);
    duk_put_prop_index(c, -2, (duk_uarridx_t)i);
  }
  adopt(c, type);
}

void pushMFVec3f(duk_context *c, const MFVec3f &points) {
  if (points.empty() || !pushFieldPrototype(c, "SFVec3f")) {
    pushMF(c, "MFVec3f", points, pushSFVec3f);
    return;
  }
  // All elements use the same prototype. Keep it on the stack for the loop
  // and attach it after writing the components, as for a standalone SFVec3f.
  const duk_idx_t prototype = duk_get_top_index(c);
  pushMF(c, "MFVec3f", points, [prototype](duk_context *ctx, const SFVec3f &v) {
    pushSFVec3fObject(ctx, v);
    duk_dup(ctx, prototype);
    duk_set_prototype(ctx, -2);
  });
  duk_remove(c, prototype);
}

template <typename Vec, typename ToElem>
Vec toMF(duk_context *c, duk_idx_t arrIdx, X3DFieldType type, ToElem toElem) {
  Vec out;
  // Normalize to absolute index so element access stays valid as we push.
  duk_idx_t a = duk_normalize_index(c, arrIdx);
  if (!duk_is_object(c, a)) return out;
  duk_get_prop_string(c, a, "length");
  duk_uarridx_t n = duk_is_number(c, -1) ? (duk_uarridx_t)duk_get_uint(c, -1) : 0;
  duk_pop(c);
  if (n > ScriptEngine::kMaxMFLength)
    (void)duk_range_error(c, "MF value has %lu elements; the limit is %lu", (unsigned long)n,
                    (unsigned long)ScriptEngine::kMaxMFLength);
  out.reserve(n);
  for (duk_uarridx_t i = 0; i < n; ++i) {
    duk_get_prop_index(c, a, i);
    // `length` can grow past the assigned elements.
    out.push_back(duk_is_undefined(c, -1) ? mfElementDefault<typename Vec::value_type>(type)
                                          : toElem(c, -1));
    duk_pop(c);
  }
  return out;
}

MFVec3f toMFVec3f(duk_context *c, duk_idx_t i) {
  const duk_idx_t array = duk_normalize_index(c, i);
  // Reuse the interned component names for the entire array. Ordinary
  // property reads still honor getters and proxies on script-supplied values.
  duk_push_literal(c, "x");
  duk_push_literal(c, "y");
  duk_push_literal(c, "z");
  const duk_idx_t x = duk_get_top(c) - 3;
  auto points = toMF<MFVec3f>(c, array, X3DFieldType::MFVec3f, [x](duk_context *ctx, duk_idx_t element) {
    element = duk_normalize_index(ctx, element);
    auto component = [&](duk_idx_t key) {
      duk_dup(ctx, key);
      duk_get_prop(ctx, element);
      const auto value = static_cast<float>(duk_get_number_default(ctx, -1, 0.0));
      duk_pop(ctx);
      return value;
    };
    return SFVec3f{component(x), component(x + 1), component(x + 2)};
  });
  duk_pop_3(c);
  return points;
}

// SFMatrix <-> JS: a flat row-major array of N*N numbers, with the prototype of
// field type `type`.
template <typename M, int N> void pushSFMatrix(duk_context *c, const M &m, const char *type) {
  duk_push_array(c);
  duk_uarridx_t k = 0;
  for (int r = 0; r < N; ++r)
    for (int col = 0; col < N; ++col) {
      duk_push_number(c, static_cast<double>(m.matrix[r][col]));
      duk_put_prop_index(c, -2, k++);
    }
  adopt(c, type);
}
template <typename M, int N, typename T>
M toSFMatrix(duk_context *c, duk_idx_t idx) {
  M m{};
  duk_idx_t a = duk_normalize_index(c, idx);
  if (!duk_is_object(c, a)) return m;
  duk_uarridx_t k = 0;
  for (int r = 0; r < N; ++r)
    for (int col = 0; col < N; ++col) {
      duk_get_prop_index(c, a, k++);
      m.matrix[r][col] = static_cast<T>(duk_to_number(c, -1));
      duk_pop(c);
    }
  return m;
}

// SFImage <-> JS (ISO 19777-1 ECMAScript binding): an object with x, y, comp,
// and array (MFInt32 of packed pixels, high-byte-first — same packing as the
// wire form fmtImage/parseImage in FieldValueIO). `data` holds the raw
// width*height*numComponents bytes; each pixel packs numComponents bytes into
// one unsigned integer.
void pushSFImage(duk_context *c, const SFImage &img) {
  duk_push_object(c);
  putNumberProp(c, "x", img.width);
  putNumberProp(c, "y", img.height);
  putNumberProp(c, "comp", img.numComponents);
  duk_push_array(c);
  const int nc = img.numComponents;
  const std::size_t pixels =
      (nc > 0) ? (img.data.size() / static_cast<std::size_t>(nc)) : 0;
  for (std::size_t p = 0; p < pixels; ++p) {
    unsigned long packed = 0;
    for (int b = 0; b < nc; ++b) {
      packed = (packed << 8) |
               static_cast<unsigned long>(img.data[p * nc + b]);
    }
    duk_push_number(c, static_cast<double>(packed));
    duk_put_prop_index(c, -2, (duk_uarridx_t)p);
  }
  duk_put_prop_string(c, -2, "array");
  adopt(c, "SFImage");
}
// `pixelBudget` is the pixels still allowed in this conversion: kMaxMFLength
// for one SFImage, shared by every image of an MFImage so the native copy stays
// bounded however the script splits it.
SFImage toSFImage(duk_context *c, duk_idx_t idx, std::size_t &pixelBudget) {
  SFImage img{0, 0, 0, {}};
  duk_idx_t a = duk_normalize_index(c, idx);
  if (!duk_is_object(c, a)) return img;
  // Script values are untrusted: a negative, NaN or huge dimension would wrap
  // the unsigned pixel count, and comp outside [0,4] would over-shift.
  const auto dim = [](double v) { return v > 0 && v < 2147483647.0 ? static_cast<int>(v) : 0; };
  img.width = dim(getNumberProp(c, a, "x"));
  img.height = dim(getNumberProp(c, a, "y"));
  img.numComponents = std::min(dim(getNumberProp(c, a, "comp")), 4);
  const int nc = img.numComponents;
  const std::size_t pixels = static_cast<std::size_t>(img.width) *
                             static_cast<std::size_t>(img.height);
  duk_get_prop_string(c, a, "array");
  duk_idx_t arr = duk_normalize_index(c, -1);
  if (duk_is_object(c, arr)) {
    duk_get_prop_string(c, arr, "length");
    duk_uarridx_t n =
        duk_is_number(c, -1) ? (duk_uarridx_t)duk_get_uint(c, -1) : 0;
    duk_pop(c);
    const std::size_t count = std::min<std::size_t>(n, pixels);
    if (count > pixelBudget)
      (void)duk_range_error(c, "SFImage data has more than %lu pixels in one value",
                      (unsigned long)ScriptEngine::kMaxMFLength);
    pixelBudget -= count;
    img.data.reserve(count * static_cast<std::size_t>(nc));
    for (duk_uarridx_t p = 0; p < count; ++p) {
      duk_get_prop_index(c, arr, p);
      // Bitwise operators make a pixel with a high red byte negative: wrap it,
      // which duk_get_uint would clamp to 0.
      const duk_uint32_t packed = duk_is_number(c, -1) ? duk_to_uint32(c, -1) : 0;
      duk_pop(c);
      for (int b = nc - 1; b >= 0; --b) {
        img.data.push_back(
            static_cast<unsigned char>((packed >> (8 * b)) & 0xFF));
      }
    }
  }
  duk_pop(c);  // array
  return img;
}

} // namespace

// pushValue: std::any -> JS, by X3DFieldType.

void ecmascript::pushValue(duk_context *ctx, const std::any &value, X3DFieldType type) {
  // An empty value reads as the type's §5.3 default (SFTime -1, identity
  // matrices, ...); the per-case fallbacks cover the types it leaves empty.
  const std::any defaulted = value.has_value() ? std::any{} : fieldTypeDefault(type);
  const std::any &v = value.has_value() ? value : defaulted;
  auto has = v.has_value();
  switch (type) {
    // scalars
    case X3DFieldType::SFBool:
      duk_push_boolean(ctx, has && std::any_cast<SFBool>(v)); return;
    case X3DFieldType::SFInt32:
      duk_push_int(ctx, has ? std::any_cast<SFInt32>(v) : 0); return;
    case X3DFieldType::SFFloat:
      duk_push_number(ctx, has ? std::any_cast<SFFloat>(v) : 0.0f); return;
    case X3DFieldType::SFDouble:
      duk_push_number(ctx, has ? std::any_cast<SFDouble>(v) : 0.0); return;
    case X3DFieldType::SFTime:
      duk_push_number(ctx, has ? std::any_cast<SFTime>(v) : 0.0); return;
    case X3DFieldType::SFString: {
      SFString s = has ? std::any_cast<SFString>(v) : SFString{};
      duk_push_lstring(ctx, s.data(), s.size());
      return;
    }
    // structured SF
    case X3DFieldType::SFVec2f:
      pushSFVec2f(ctx, has ? std::any_cast<SFVec2f>(v) : SFVec2f{}); return;
    case X3DFieldType::SFVec2d:
      pushSFVec2d(ctx, has ? std::any_cast<SFVec2d>(v) : SFVec2d{}); return;
    case X3DFieldType::SFVec3f:
      pushSFVec3f(ctx, has ? std::any_cast<SFVec3f>(v) : SFVec3f{}); return;
    case X3DFieldType::SFVec3d:
      pushSFVec3d(ctx, has ? std::any_cast<SFVec3d>(v) : SFVec3d{}); return;
    case X3DFieldType::SFVec4f:
      pushSFVec4f(ctx, has ? std::any_cast<SFVec4f>(v) : SFVec4f{}); return;
    case X3DFieldType::SFVec4d:
      pushSFVec4d(ctx, has ? std::any_cast<SFVec4d>(v) : SFVec4d{}); return;
    case X3DFieldType::SFQuaternion:
      pushSFQuaternion(ctx, has ? std::any_cast<SFQuaternion>(v) : SFQuaternion{}); return;
    case X3DFieldType::SFColor:
      pushSFColor(ctx, has ? std::any_cast<SFColor>(v) : SFColor{}); return;
    case X3DFieldType::SFColorRGBA:
      pushSFColorRGBA(ctx, has ? std::any_cast<SFColorRGBA>(v) : SFColorRGBA{});
      return;
    case X3DFieldType::SFRotation:
      pushSFRotation(ctx, has ? std::any_cast<SFRotation>(v) : SFRotation{0, 0, 1, 0});
      return;
    case X3DFieldType::SFNode:
      pushNode(ctx, has ? std::any_cast<SFNode>(v) : SFNode{}); return;
    // MF
    case X3DFieldType::MFBool: {
      MFBool d = has ? std::any_cast<MFBool>(v) : MFBool{};
      pushMF(ctx, "MFBool", d, [](duk_context *c, bool b) { duk_push_boolean(c, b); });
      return;
    }
    case X3DFieldType::MFInt32: {
      MFInt32 d = has ? std::any_cast<MFInt32>(v) : MFInt32{};
      pushMF(ctx, "MFInt32", d, [](duk_context *c, int x) { duk_push_int(c, x); });
      return;
    }
    case X3DFieldType::MFFloat: {
      MFFloat d = has ? std::any_cast<MFFloat>(v) : MFFloat{};
      pushMF(ctx, "MFFloat", d, [](duk_context *c, float x) { duk_push_number(c, x); });
      return;
    }
    case X3DFieldType::MFDouble: {
      MFDouble d = has ? std::any_cast<MFDouble>(v) : MFDouble{};
      pushMF(ctx, "MFDouble", d, [](duk_context *c, double x) { duk_push_number(c, x); });
      return;
    }
    case X3DFieldType::MFTime: {
      MFTime d = has ? std::any_cast<MFTime>(v) : MFTime{};
      pushMF(ctx, "MFTime", d, [](duk_context *c, double x) { duk_push_number(c, x); });
      return;
    }
    case X3DFieldType::MFString: {
      MFString d = has ? std::any_cast<MFString>(v) : MFString{};
      pushMF(ctx, "MFString", d, [](duk_context *c, const std::string &s) {
        duk_push_lstring(c, s.data(), s.size());
      });
      return;
    }
    case X3DFieldType::MFColor: {
      MFColor d = has ? std::any_cast<MFColor>(v) : MFColor{};
      pushMF(ctx, "MFColor", d, pushSFColor); return;
    }
    case X3DFieldType::MFColorRGBA: {
      MFColorRGBA d = has ? std::any_cast<MFColorRGBA>(v) : MFColorRGBA{};
      pushMF(ctx, "MFColorRGBA", d, pushSFColorRGBA); return;
    }
    case X3DFieldType::MFVec2f: {
      MFVec2f d = has ? std::any_cast<MFVec2f>(v) : MFVec2f{};
      pushMF(ctx, "MFVec2f", d, pushSFVec2f); return;
    }
    case X3DFieldType::MFVec2d: {
      MFVec2d d = has ? std::any_cast<MFVec2d>(v) : MFVec2d{};
      pushMF(ctx, "MFVec2d", d, pushSFVec2d); return;
    }
    case X3DFieldType::MFVec3f: {
      if (has) pushMFVec3f(ctx, std::any_cast<const MFVec3f &>(v));
      else duk_push_array(ctx);
      return;
    }
    case X3DFieldType::MFVec3d: {
      MFVec3d d = has ? std::any_cast<MFVec3d>(v) : MFVec3d{};
      pushMF(ctx, "MFVec3d", d, pushSFVec3d); return;
    }
    case X3DFieldType::MFVec4f: {
      MFVec4f d = has ? std::any_cast<MFVec4f>(v) : MFVec4f{};
      pushMF(ctx, "MFVec4f", d, pushSFVec4f); return;
    }
    case X3DFieldType::MFVec4d: {
      MFVec4d d = has ? std::any_cast<MFVec4d>(v) : MFVec4d{};
      pushMF(ctx, "MFVec4d", d, pushSFVec4d); return;
    }
    case X3DFieldType::MFQuaternion: {
      MFQuaternion d = has ? std::any_cast<MFQuaternion>(v) : MFQuaternion{};
      pushMF(ctx, "MFQuaternion", d, pushSFQuaternion); return;
    }
    case X3DFieldType::MFRotation: {
      MFRotation d = has ? std::any_cast<MFRotation>(v) : MFRotation{};
      pushMF(ctx, "MFRotation", d, pushSFRotation); return;
    }
    case X3DFieldType::MFNode: {
      MFNode d = has ? std::any_cast<MFNode>(v) : MFNode{};
      pushMF(ctx, "MFNode", d, pushNode); return;
    }
    // matrices: flat row-major arrays
    case X3DFieldType::SFMatrix3f:
      pushSFMatrix<SFMatrix3f, 3>(ctx, has ? std::any_cast<SFMatrix3f>(v)
                                            : SFMatrix3f{}, "SFMatrix3f");
      return;
    case X3DFieldType::SFMatrix4f:
      pushSFMatrix<SFMatrix4f, 4>(ctx, has ? std::any_cast<SFMatrix4f>(v)
                                            : SFMatrix4f{}, "SFMatrix4f");
      return;
    case X3DFieldType::SFMatrix3d:
      pushSFMatrix<SFMatrix3d, 3>(ctx, has ? std::any_cast<SFMatrix3d>(v)
                                            : SFMatrix3d{}, "SFMatrix3d");
      return;
    case X3DFieldType::SFMatrix4d:
      pushSFMatrix<SFMatrix4d, 4>(ctx, has ? std::any_cast<SFMatrix4d>(v)
                                             : SFMatrix4d{}, "SFMatrix4d");
      return;
    // images: spec-canonical {x, y, comp, array} (19777-1 ECMAScript)
    case X3DFieldType::SFImage:
      pushSFImage(ctx, has ? std::any_cast<SFImage>(v) : SFImage{});
      return;
    case X3DFieldType::MFImage: {
      MFImage d = has ? std::any_cast<MFImage>(v) : MFImage{};
      pushMF(ctx, "MFImage", d, pushSFImage); return;
    }
    // MF matrices: arrays of flat row-major matrices
    case X3DFieldType::MFMatrix3f: {
      MFMatrix3f d = has ? std::any_cast<MFMatrix3f>(v) : MFMatrix3f{};
      pushMF(ctx, "MFMatrix3f", d, [](duk_context *c, const SFMatrix3f &m) {
        pushSFMatrix<SFMatrix3f, 3>(c, m, "SFMatrix3f");
      });
      return;
    }
    case X3DFieldType::MFMatrix4f: {
      MFMatrix4f d = has ? std::any_cast<MFMatrix4f>(v) : MFMatrix4f{};
      pushMF(ctx, "MFMatrix4f", d, [](duk_context *c, const SFMatrix4f &m) {
        pushSFMatrix<SFMatrix4f, 4>(c, m, "SFMatrix4f");
      });
      return;
    }
    case X3DFieldType::MFMatrix3d: {
      MFMatrix3d d = has ? std::any_cast<MFMatrix3d>(v) : MFMatrix3d{};
      pushMF(ctx, "MFMatrix3d", d, [](duk_context *c, const SFMatrix3d &m) {
        pushSFMatrix<SFMatrix3d, 3>(c, m, "SFMatrix3d");
      });
      return;
    }
    case X3DFieldType::MFMatrix4d: {
      MFMatrix4d d = has ? std::any_cast<MFMatrix4d>(v) : MFMatrix4d{};
      pushMF(ctx, "MFMatrix4d", d, [](duk_context *c, const SFMatrix4d &m) {
        pushSFMatrix<SFMatrix4d, 4>(c, m, "SFMatrix4d");
      });
      return;
    }
    default:
      // Unsupported/exotic type (enums): push undefined.
      duk_push_undefined(ctx);
      return;
  }
}

// toValue: JS -> std::any, by X3DFieldType.

std::any ecmascript::toValue(duk_context *ctx, duk_idx_t i, X3DFieldType type) {
  i = duk_normalize_index(ctx, i);
  switch (type) {
    case X3DFieldType::SFBool:
      return SFBool(duk_to_boolean(ctx, i));
    case X3DFieldType::SFInt32:
      return SFInt32(duk_to_int(ctx, i));
    case X3DFieldType::SFFloat:
      return SFFloat((float)duk_to_number(ctx, i));
    case X3DFieldType::SFDouble:
      return SFDouble(duk_to_number(ctx, i));
    case X3DFieldType::SFTime:
      return SFTime(duk_to_number(ctx, i));
    case X3DFieldType::SFString: {
      duk_size_t length = 0;
      const char *s = duk_to_lstring(ctx, i, &length);
      return SFString(s ? s : "", length);
    }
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
      return toMF<MFBool>(ctx, i, X3DFieldType::MFBool, [](duk_context *c, duk_idx_t j) {
        return SFBool(duk_to_boolean(c, j));
      });
    case X3DFieldType::MFInt32:
      return toMF<MFInt32>(ctx, i, X3DFieldType::MFInt32, [](duk_context *c, duk_idx_t j) {
        return SFInt32(duk_to_int(c, j));
      });
    case X3DFieldType::MFFloat:
      return toMF<MFFloat>(ctx, i, X3DFieldType::MFFloat, [](duk_context *c, duk_idx_t j) {
        return SFFloat((float)duk_to_number(c, j));
      });
    case X3DFieldType::MFDouble:
      return toMF<MFDouble>(ctx, i, X3DFieldType::MFDouble, [](duk_context *c, duk_idx_t j) {
        return SFDouble(duk_to_number(c, j));
      });
    case X3DFieldType::MFTime:
      return toMF<MFTime>(ctx, i, X3DFieldType::MFTime, [](duk_context *c, duk_idx_t j) {
        return SFTime(duk_to_number(c, j));
      });
    case X3DFieldType::MFString:
      return toMF<MFString>(ctx, i, X3DFieldType::MFString,
                            [left = ScriptEngine::kMaxMFStringBytes](duk_context *c, duk_idx_t j) mutable {
        duk_size_t length = 0;
        const char *s = duk_to_lstring(c, j, &length);
        if (length > left)
          (void)duk_range_error(c, "MFString value has over %lu bytes of text",
                                (unsigned long)ScriptEngine::kMaxMFStringBytes);
        left -= length;
        return SFString(s ? s : "", length);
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
      return toMFVec3f(ctx, i);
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
      return toMF<MFNode>(ctx, i, X3DFieldType::MFNode, [](duk_context *c, duk_idx_t j) {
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
        return toMF<MFImage>(ctx, i, X3DFieldType::MFImage, [&budget](duk_context *c, duk_idx_t v) {
          return toSFImage(c, v, budget);
        });
      }
    case X3DFieldType::MFMatrix3f:
      return toMF<MFMatrix3f>(ctx, i, X3DFieldType::MFMatrix3f, [](duk_context *c, duk_idx_t j) {
        return toSFMatrix<SFMatrix3f, 3, float>(c, j);
      });
    case X3DFieldType::MFMatrix4f:
      return toMF<MFMatrix4f>(ctx, i, X3DFieldType::MFMatrix4f, [](duk_context *c, duk_idx_t j) {
        return toSFMatrix<SFMatrix4f, 4, float>(c, j);
      });
    case X3DFieldType::MFMatrix3d:
      return toMF<MFMatrix3d>(ctx, i, X3DFieldType::MFMatrix3d, [](duk_context *c, duk_idx_t j) {
        return toSFMatrix<SFMatrix3d, 3, double>(c, j);
      });
    case X3DFieldType::MFMatrix4d:
      return toMF<MFMatrix4d>(ctx, i, X3DFieldType::MFMatrix4d, [](duk_context *c, duk_idx_t j) {
        return toSFMatrix<SFMatrix4d, 4, double>(c, j);
      });
    default:
      return {};
  }
}

// Browser global object — native callbacks bound to the script's SaiContext.

namespace {

// Helper: fetch the SaiContext for the running native call (or nullptr).
// The SaiContext* is stamped on each Browser method/getter as a hidden own
// property at install time (see installBrowser), so the C callback recovers it
// from the currently-running function without touching the private Entry type.
SaiContext *saiOf(duk_context *ctx) {
  duk_push_current_function(ctx);
  duk_get_prop_string(ctx, -1, "\xff" "sai");
  void *p = duk_get_pointer(ctx, -1);
  duk_pop_2(ctx);
  return static_cast<SaiContext *>(p);
}

duk_ret_t browser_print(duk_context *ctx) {
  SaiContext *sai = saiOf(ctx);
  const char *s = duk_safe_to_string(ctx, 0);
  if (sai && s) sai->print(s);
  return 0;
}

duk_ret_t browser_getName(duk_context *ctx) {
  SaiContext *sai = saiOf(ctx);
  duk_push_string(ctx, sai ? sai->getName().c_str() : "");
  return 1;
}

duk_ret_t browser_getVersion(duk_context *ctx) {
  SaiContext *sai = saiOf(ctx);
  duk_push_string(ctx, sai ? sai->getVersion().c_str() : "");
  return 1;
}

duk_ret_t browser_getCurrentTime(duk_context *ctx) {
  SaiContext *sai = saiOf(ctx);
  duk_push_number(ctx, sai && sai->active() ? sai->currentTime() : 0.0);
  return 1;
}

duk_ret_t browser_getCurrentFrameRate(duk_context *ctx) {
  SaiContext *sai = saiOf(ctx);
  duk_push_number(ctx, sai ? sai->currentFrameRate() : 0.0);
  return 1;
}

} // namespace

// SFNode field access (ISO/IEC 19777-1: an SFNode's properties are the node's
// fields). `node.translation` reads through SaiContext::getField; an
// assignment goes through SaiContext::setField, so the directOutput gate and
// the self-write/cross-write rules are the ones documented there. Unknown
// names read as undefined; a write to an unknown or non-input field throws.
namespace {

// Throw `message` as the ISO/IEC 19777-1 6.4 exception object its SAI token
// names (BrowserServices.hpp saiErrorFor), else as a TypeError.
duk_ret_t throwScriptError(duk_context *ctx, const std::string &message) {
  if (const browser::SaiError *kind = browser::saiErrorFor(message)) {
    duk_push_global_object(ctx);
    const bool ctor = duk_get_prop_string(ctx, -1, kind->object) && duk_is_constructable(ctx, -1);
    duk_get_prop_string(ctx, -2, "X3DException");
    if (ctor && duk_is_object(ctx, -1)) {
      duk_get_prop_string(ctx, -1, kind->code); // [global ctor X code]
      duk_remove(ctx, -2);                     // [global ctor code]
      duk_push_string(ctx, message.c_str());
      duk_swap_top(ctx, -2);                   // [global ctor message code]
      duk_new(ctx, 2);
      return duk_throw(ctx);
    }
    duk_pop_3(ctx);
  }
  return duk_error(ctx, DUK_ERR_TYPE_ERROR, "%s", message.c_str());
}

// String form of a node handle, so `'' + node` and print(node) work.
duk_ret_t node_toString(duk_context *ctx) {
  std::string text = "[SFNode]";
  duk_push_this(ctx);
  {
    SFNode node = extractNode(ctx, -1);
    if (node) text = "[SFNode " + node->nodeTypeName() + "]";
  }
  duk_pop(ctx);
  duk_push_string(ctx, text.c_str());
  return 1;
}

constexpr const char *kNodeFieldKey = "\xff" "x3dNodeField";
constexpr const char *kStashNodeFieldHandlerKey = "nodeFieldHandler";
constexpr const char *kStashNodeMethodsKey = "nodeMethods";

std::optional<duk_uarridx_t> arrayIndex(std::string_view key) {
  if (key.empty() || (key.size() > 1 && key.front() == '0')) return {};
  duk_uarridx_t index = 0;
  const auto end = key.data() + key.size();
  const auto [next, ec] = std::from_chars(key.data(), end, index);
  if (ec != std::errc{} || next != end || index == std::numeric_limits<duk_uarridx_t>::max())
    return {};
  return index;
}

void putFieldProperty(duk_context *ctx, duk_idx_t object) {
  duk_dup(ctx, 1);  // property
  duk_dup(ctx, 2);  // assigned value
  duk_put_prop(ctx, object);
}

void fillFieldGap(duk_context *ctx, duk_idx_t array, duk_uarridx_t end,
                  X3DFieldType type) {
  const auto start = static_cast<duk_uarridx_t>(duk_get_length(ctx, array));
  if (end <= start) return;
  const auto elementType = mfElementType(type);
  const auto initial = fieldTypeDefault(elementType);
  for (auto i = start; i < end; ++i) {
    ecmascript::pushValue(ctx, initial, elementType);
    duk_put_prop_index(ctx, array, i);
  }
}

duk_ret_t node_field_set(duk_context *ctx) {
  SaiContext *sai = stashedSai(ctx);
  const SFNode node = extractNode(ctx, 0);
  if (!sai || !node)
    return throwScriptError(ctx, "SFNode: DISPOSED node field");
  duk_get_prop_string(ctx, 0, kNodeFieldKey);
  const std::string field = duk_require_string(ctx, -1);
  duk_pop(ctx);
  const auto info = sai->fieldInfo(*node, field);
  if (!info || info->access != AccessType::InputOutput || !info->get)
    return throwScriptError(ctx, "SFNode: INVALID_ACCESS_TYPE (the field is not writable)");

  const auto snapshot = duk_normalize_index(ctx, 0);
  duk_size_t keyLength = 0;
  const char *keyText = duk_is_symbol(ctx, 1) ? nullptr : duk_to_lstring(ctx, 1, &keyLength);
  const std::string_view key = keyText ? std::string_view(keyText, keyLength) : std::string_view{};
  const bool array = duk_is_array(ctx, snapshot);
  const bool multi = std::string_view(codec::fieldTypeName(info->type)).starts_with("MF");
  const auto index = array ? arrayIndex(key) : std::optional<duk_uarridx_t>{};
  const bool length = multi && key == "length";
  // Keep reads at the committed value. Each write starts with any already
  // queued full value so fresh property lookups and older aliases merge.
  std::any value = sai->pendingDirectWrite(*node, info->x3dName);
  if (!value.has_value()) value = info->get(*node);
  ecmascript::pushValue(ctx, value, info->type);
  const auto update = duk_normalize_index(ctx, -1);
  bool component = false;
  if (!array && keyText) {
    duk_dup(ctx, 1);
    duk_get_prop(ctx, update);
    component = duk_is_number(ctx, -1) ||
                (info->type == X3DFieldType::SFImage && key == "array");
    duk_pop(ctx);
  }
  if (!component && !length && !index) {
    putFieldProperty(ctx, snapshot);  // a local JS property, not a field element
    duk_push_true(ctx);
    return 1;
  }
  if (!sai->mayWrite(node.get()))
    return duk_error(ctx, DUK_ERR_TYPE_ERROR, "SFNode: directOutput=FALSE forbids writing '%s'", field.c_str());

  // An MF write is either `length` or an element index.
  if (multi && !length && !index)
    return duk_error(ctx, DUK_ERR_TYPE_ERROR, "SFNode: invalid field element '%s'", field.c_str());
  const duk_uarridx_t element = index.value_or(0);
  if (multi) {
    const double extent = length ? duk_to_number(ctx, 2) : double(element) + 1;
    if (!(extent >= 0 && extent <= ScriptEngine::kMaxMFLength) ||
        extent != std::floor(extent))
      return duk_error(ctx, DUK_ERR_RANGE_ERROR, "SFNode: invalid MF field length");
    fillFieldGap(ctx, update, length ? static_cast<duk_uarridx_t>(extent) : element,
                 info->type);
  } else if (array && element >= duk_get_length(ctx, update)) {
    return duk_error(ctx, DUK_ERR_RANGE_ERROR, "SFNode: matrix index out of range");
  }
  putFieldProperty(ctx, update);
  std::any updated = ecmascript::toValue(ctx, update, info->type);
  try {
    sai->setField(node, info->x3dName, std::move(updated));
  } catch (const std::exception &e) {
    return throwScriptError(ctx, std::string("SFNode: ") + e.what());
  }

  // An alias can read its own updates. Plain node.field reads still marshal a
  // new value from the committed scene.
  if (multi) {
    duk_get_prop_string(ctx, update, "length");
    duk_put_prop_string(ctx, snapshot, "length");
  }
  duk_enum(ctx, update, DUK_ENUM_OWN_PROPERTIES_ONLY);
  while (duk_next(ctx, -1, true))
    duk_put_prop(ctx, snapshot);
  duk_push_true(ctx);
  return 1;
}

// As with SFNode handles, the hidden id does not retain a scene node. The
// target is the normal marshalled value, retaining its array or SF prototype.
void wrapNodeField(duk_context *ctx, const std::string &field) {
  duk_get_prop_string(ctx, 0, kNodeIdKey);
  duk_put_prop_string(ctx, -2, kNodeIdKey);
  duk_push_lstring(ctx, field.data(), field.size());
  duk_put_prop_string(ctx, -2, kNodeFieldKey);
  duk_push_global_stash(ctx);
  if (!duk_get_prop_string(ctx, -1, kStashNodeFieldHandlerKey)) {
    duk_pop(ctx);
    duk_push_object(ctx);
    duk_push_c_function(ctx, node_field_set, 4);
    duk_put_prop_string(ctx, -2, "set");
    duk_dup(ctx, -1);
    duk_put_prop_string(ctx, -3, kStashNodeFieldHandlerKey);
  }
  duk_remove(ctx, -2);
  duk_push_proxy(ctx, 0);
}

duk_ret_t node_get(duk_context *ctx) {
  if (!duk_is_string(ctx, 1) || duk_is_symbol(ctx, 1)) return 0;
  SaiContext *sai = stashedSai(ctx);
  if (!sai) return 0;
  const std::string name = duk_get_string(ctx, 1);
  if (name == "toString") {
    duk_push_c_function(ctx, node_toString, 0);
    return 1;
  }
  std::any value;
  X3DFieldType type{};
  bool found = false;
  bool writable = false;
  {
    SFNode node = extractNode(ctx, 0);
    if (node) {
      try {
        if (auto info = sai->fieldInfo(*node, name); info && info->get) {
          value = info->get(*node);
          type = info->type;
          found = true;
          writable = info->access == AccessType::InputOutput && name == info->x3dName &&
                     node.get() != &sai->script();
        }
      } catch (const std::exception &) {
        found = false;  // retired context: reads as undefined
      }
    }
  }
  if (!found) {
    // A function every node has (browser::kNodeMethodsName).
    duk_push_global_stash(ctx);
    duk_get_prop_string(ctx, -1, kStashNodeMethodsKey);
    if (!duk_is_object(ctx, -1)) return 0;
    duk_get_prop_string(ctx, -1, name.c_str());
    return 1;
  }
  ecmascript::pushValue(ctx, value, type);
  if (writable && type != X3DFieldType::SFNode && duk_is_object(ctx, -1))
    wrapNodeField(ctx, name);
  return 1;
}

duk_ret_t node_set(duk_context *ctx) {
  SaiContext *sai = stashedSai(ctx);
  char err[256] = {0};
  if (!sai || !duk_is_string(ctx, 1) || duk_is_symbol(ctx, 1)) {
    std::snprintf(err, sizeof err, "not a field");
  } else {
    const std::string name = duk_get_string(ctx, 1);
    std::optional<FieldInfo> info;
    SFNode node = extractNode(ctx, 0);
    try {
      if (node) info = sai->fieldInfo(*node, name);
    } catch (const std::exception &) {
    }
    if (!node) {
      std::snprintf(err, sizeof err, "DISPOSED node");
    } else if (!info) {
      std::snprintf(err, sizeof err, "INVALID_FIELD '%s' on %s", name.c_str(),
                    node->nodeTypeName().c_str());
    } else if (info->access != AccessType::InputOnly &&
               info->access != AccessType::InputOutput) {
      std::snprintf(err, sizeof err,
                    "INVALID_ACCESS_TYPE: field '%s' is not writable at run time", name.c_str());
    } else {
      // toValue may run script (getters), which may throw; nothing owning is
      // live across it except `node`/`info`, released by C++ unwinding.
      std::any value = ecmascript::toValue(ctx, 2, info->type);
      try {
        sai->setField(node, info->x3dName, std::move(value));
      } catch (const std::exception &e) {
        std::snprintf(err, sizeof err, "%s", e.what());
        if (!err[0]) std::snprintf(err, sizeof err, "failed");
      }
    }
  }
  if (err[0]) return throwScriptError(ctx, std::string("SFNode: ") + err);
  duk_push_true(ctx);
  return 1;
}

// Browser.addRoute / deleteRoute (fromNode, fromField, toNode, toField).
//
// Errors raised here unwind as C++ exceptions (DUK_USE_CPP_EXCEPTIONS), so
// destructors run either way. The field names are still coerced first, and the
// JS error is raised only after the inner scope (the owning SFNodes and the
// caught std::exception) has unwound, so no C++ object is live mid-throw.
template <typename Op>
duk_ret_t routeOp(duk_context *ctx, const char *name, Op op) {
  SaiContext *sai = saiOf(ctx);
  if (!sai) return 0;
  const char *fromField = duk_to_string(ctx, 1);
  const char *toField = duk_to_string(ctx, 3);
  char err[256] = {0};
  {
    SFNode from = extractNode(ctx, 0);
    SFNode to = extractNode(ctx, 2);
    try {
      op(*sai, from.get(), fromField ? fromField : "", to.get(),
         toField ? toField : "");
    } catch (const std::exception &e) {
      std::snprintf(err, sizeof err, "%s", e.what());
      if (!err[0]) std::snprintf(err, sizeof err, "failed");
    }
  }
  if (err[0]) return duk_error(ctx, DUK_ERR_ERROR, "%s: %s", name, err);
  return 0;
}

// Browser.createX3DFromString / createVrmlFromString (text). Returns the new
// root nodes as an MFNode array; the array also carries itself as `rootNodes`,
// so both `nodes[0]` and the SAI `scene.rootNodes` spelling work.
duk_ret_t browser_createFromString(duk_context *ctx) {
  SaiContext *sai = saiOf(ctx);
  duk_size_t length = 0;
  const char *text = duk_to_lstring(ctx, 0, &length);
  char err[256] = {0};
  MFNode nodes;
  if (!sai) {
    std::snprintf(err, sizeof err, "no browser");
  } else {
    try {
      nodes = sai->createX3DFromString(std::string(text ? text : "", length));
    } catch (const std::exception &e) {
      std::snprintf(err, sizeof err, "%s", e.what());
      if (!err[0]) std::snprintf(err, sizeof err, "failed");
      nodes.clear();
    }
  }
  if (err[0]) {
    // Release the owning vector before the non-local exit.
    MFNode().swap(nodes);
    return duk_error(ctx, DUK_ERR_ERROR, "createX3DFromString: %s", err);
  }
  ecmascript::pushValue(ctx, std::any(nodes), X3DFieldType::MFNode);
  // Non-enumerable: the self reference must not show up in JSON.stringify or
  // in a for-in over the array.
  duk_push_string(ctx, "rootNodes");
  duk_dup(ctx, -2);
  duk_def_prop(ctx, -3, DUK_DEFPROP_HAVE_VALUE | DUK_DEFPROP_SET_WRITABLE |
                            DUK_DEFPROP_CLEAR_ENUMERABLE |
                            DUK_DEFPROP_SET_CONFIGURABLE);
  return 1;
}

duk_ret_t browser_addRoute(duk_context *ctx) {
  return routeOp(ctx, "addRoute",
                 [](SaiContext &sai, X3DNode *from, const char *fromField,
                    X3DNode *to, const char *toField) {
                   sai.addRoute(from, fromField, to, toField);
                 });
}

duk_ret_t browser_deleteRoute(duk_context *ctx) {
  return routeOp(ctx, "deleteRoute",
                 [](SaiContext &sai, X3DNode *from, const char *fromField,
                    X3DNode *to, const char *toField) {
                   sai.deleteRoute(from, fromField, to, toField);
                 });
}

// Browser[browser::kNativeName](name, ...args): the shared service table
// (BrowserServices.hpp). Arguments convert to the service's field types; the
// error is raised after the C++ scope unwinds, as in routeOp.
duk_ret_t browser_call(duk_context *ctx) {
  SaiContext *sai = saiOf(ctx);
  const duk_idx_t argc = duk_get_top(ctx);
  const char *name = argc > 0 ? duk_safe_to_string(ctx, 0) : "";
  const browser::Op *op = browser::findOp(name ? name : "");
  char err[256] = {0};
  bool pushed = false;
  if (!sai || !op) {
    std::snprintf(err, sizeof err, "no service '%s'", name ? name : "");
  } else {
    std::vector<std::any> args;
    args.reserve(op->args.size());
    for (std::size_t i = 0; i < op->args.size(); ++i)
      args.push_back(ecmascript::toValue(ctx, static_cast<duk_idx_t>(i + 1), op->args[i]));
    std::any result;
    try {
      result = op->call(*sai, args);
    } catch (const std::bad_alloc &) {
      throw;
    } catch (const std::exception &e) {
      std::snprintf(err, sizeof err, "%s", e.what());
      if (!err[0]) std::snprintf(err, sizeof err, "failed");
    }
    if (!err[0] && op->result) {
      ecmascript::pushValue(ctx, result, *op->result);
      pushed = true;
    }
  }
  if (err[0]) return duk_error(ctx, DUK_ERR_ERROR, "%s: %s", op ? op->name : "Browser", err);
  return pushed ? 1 : 0;
}

// Define one Browser method, stamping the SaiContext* on it so the C callback
// can recover it (avoids depending on the private Entry layout).
void defineBrowserMethod(duk_context *ctx, const char *name,
                         duk_c_function fn, duk_idx_t nargs, SaiContext *sai) {
  duk_push_c_function(ctx, fn, nargs);
  duk_push_pointer(ctx, sai);
  duk_put_prop_string(ctx, -2, "\xff" "sai");
  duk_put_prop_string(ctx, -2, name);
}

// Define a Browser accessor (getter) property backed by a C function.
void defineBrowserGetter(duk_context *ctx, const char *name, duk_c_function fn,
                         SaiContext *sai) {
  duk_push_string(ctx, name);
  duk_push_c_function(ctx, fn, 0);
  duk_push_pointer(ctx, sai);
  duk_put_prop_string(ctx, -2, "\xff" "sai");
  duk_def_prop(ctx, -3,
               DUK_DEFPROP_HAVE_GETTER | DUK_DEFPROP_SET_ENUMERABLE |
                   DUK_DEFPROP_SET_CONFIGURABLE);
}

// Deterministic Date is provided natively through DUK_USE_DATE_GET_NOW
// (duk_config.h -> x3d_duktape_date_now_ms above): Duktape's own Date reads the
// injected clock, so no JS shim or global rebinding is needed here.

} // namespace

// Duktape's DUK_USE_DATE_GET_NOW provider (declared in duk_config.h). Returns
// the currently-executing script's injected clock in milliseconds. Outside a
// script (e.g. Duktape seeding its RNG at heap creation) there is no active
// SaiContext, so fall back to the wall clock.
extern "C" double x3d_duktape_date_now_ms(void * /*thr*/) {
  if (t_activeSai) return t_activeSai->active() ? t_activeSai->currentTime() * 1000.0 : 0.0;
  using namespace std::chrono;
  return duration<double, std::milli>(system_clock::now().time_since_epoch())
      .count();
}

namespace ecmascript {

/// One loaded script: its Duktape heap and the runtime objects it serves.
struct Entry {
  duk_context *ctx = nullptr;
  X3DNode *node = nullptr;  // owning Script node (not owned here)
  SaiContext *sai = nullptr; // SAI surface (not owned here)
  // The heap's udata: read by Duktape's exec-timeout check (callBudget())
  // and by the counting allocator (memoryLimit()). Must outlive the heap.
  std::unique_ptr<HeapState> heap;
  // Each outputOnly field's value as this program last emitted it.
  // An unassigned outputOnly global emits only when it differs from this
  // (an in-place change), so a fresh program does not re-send its defaults
  // over values an earlier program emitted.
  struct OutputState {
    explicit OutputState(const std::string &name)
        : assignedKey(outputFieldValueKey(name) + ":assigned") {}

    std::string assignedKey;
    std::any lastValue;
  };
  std::unordered_map<std::string, OutputState> outputs;
  // Script code may have run since the last complete readback. Without it
  // the author globals still hold what that readback saw.
  bool unread = true;
};

} // namespace ecmascript

using Entry = ecmascript::Entry;
using ecmascript::HeapState;
using ecmascript::pushValue;
using ecmascript::toValue;

struct EcmaScriptBackend::Impl {
  // Next handle to mint (starts at 1 so 0 stays kInvalidScriptHandle).
  ScriptHandle nextHandle = 1;
  // Live heaps indexed by handle value. Stable addresses (node-based map) so
  // the stashed Entry* pointer remains valid for the heap's lifetime.
  std::unordered_map<ScriptHandle, Entry> entries;

  Entry *entryFor(ScriptHandle handle) {
    auto it = entries.find(handle);
    return (it != entries.end()) ? &it->second : nullptr;
  }
};

namespace {

// Call a zero-arg global function by name, if it exists.
void callGlobalNoArgs(Entry &e, const char *fnName);

// Author-field marshalling.
// seedAuthorGlobals: push each readable author field's boxed initialValue
//   (from the DynamicFieldStore) into a JS global of the field's name, so the
//   script reads its authored defaults. Called once at initialize() time.
// readbackAuthorGlobals: after a handler runs, read each readable author field
//   (outputOnly/inputOutput) JS global back into the store and post it as a
//   cascade event (carrying the triggering `timestamp`) via the script's
//   SaiContext, so an author output write drives ROUTEs. Skips a field whose
//   JS global is undefined (the handler never assigned it).
void seedAuthorGlobals(Entry &e);
void readbackAuthorGlobals(Entry &e);

// Install the Browser global object on a fresh context, bound to the Entry's
// SaiContext (stamped on each Browser method so native callbacks recover it).
void installBrowser(duk_context *ctx, Entry *entry) {
  SaiContext *sai = entry ? entry->sai : nullptr;

  // global Browser object.
  duk_push_global_object(ctx);
  duk_push_object(ctx);  // Browser

  // properties: currentTime, currentFrameRate (getters).
  defineBrowserGetter(ctx, "currentTime", browser_getCurrentTime, sai);
  defineBrowserGetter(ctx, "currentFrameRate", browser_getCurrentFrameRate, sai);

  // methods.
  defineBrowserMethod(ctx, "getName", browser_getName, 0, sai);
  defineBrowserMethod(ctx, "getVersion", browser_getVersion, 0, sai);
  defineBrowserMethod(ctx, "print", browser_print, 1, sai);
  defineBrowserMethod(ctx, "addRoute", browser_addRoute, 4, sai);
  defineBrowserMethod(ctx, "deleteRoute", browser_deleteRoute, 4, sai);
  defineBrowserMethod(ctx, "createX3DFromString", browser_createFromString, 1, sai);
  defineBrowserMethod(ctx, "createVrmlFromString", browser_createFromString, 1, sai);
  defineBrowserMethod(ctx, browser::kNativeName, browser_call, DUK_VARARGS, sai);

  duk_put_prop_string(ctx, -2, "Browser");  // global.Browser = {...}
  duk_pop(ctx);                              // pop global object
}

} // namespace

EcmaScriptBackend::EcmaScriptBackend() : impl_(std::make_unique<Impl>()) {}

// Destructor — destroy every live duk_context.

EcmaScriptBackend::~EcmaScriptBackend() {
  for (auto &[handle, entry] : impl_->entries) {
    if (entry.ctx) {
      duk_destroy_heap(entry.ctx);
    }
  }
}

// The scripts every heap starts with, compiled once per process: loading the
// result costs far less than compiling them for every Script.
namespace {
struct Prelude {
  std::string bytecode;

  // Compiles in a heap of its own: no script's memory cap or budget applies.
  // Throws std::bad_alloc on failure; the sources are constants that compile.
  Prelude(const char *name, const char *source) {
    ScriptEngine::MemoryTotal total;
    total.limit = 0;
    HeapState heap;
    heap.limit = 0;
    heap.total = &total;
    const std::unique_ptr<duk_context, decltype(&duk_destroy_heap)> ctx(
        duk_create_heap(heapAlloc, heapRealloc, heapFree, &heap, nullptr), &duk_destroy_heap);
    if (!ctx) throw std::bad_alloc();
    duk_push_string(ctx.get(), source);
    duk_push_string(ctx.get(), name);
    const auto compile = [](duk_context *c, void *) -> duk_ret_t {
      duk_compile(c, DUK_COMPILE_EVAL);
      duk_dump_function(c);
      return 1;
    };
    if (duk_safe_call(ctx.get(), compile, nullptr, 2, 1) != DUK_EXEC_SUCCESS) throw std::bad_alloc();
    duk_size_t size = 0;
    const void *bytes = duk_get_buffer(ctx.get(), -1, &size);
    bytecode.assign(static_cast<const char *>(bytes), size);
  }

  // Run it and leave its value on the stack.
  void run(duk_context *ctx) const {
    std::memcpy(duk_push_fixed_buffer(ctx, bytecode.size()), bytecode.data(), bytecode.size());
    duk_load_function(ctx);
    duk_call(ctx, 0);
  }
};

struct Preludes {
  Prelude fieldTypes{"<field-types>", kFieldTypesPrelude};
  Prelude browser{"<browser>", browser::kBrowserPrelude};
};

const Preludes &preludes() {
  static const Preludes compiled;
  return compiled;
}
} // namespace

// load(): create duk_context, install Browser, eval source, return handle.

std::string EcmaScriptBackend::syntaxError(std::string_view source) {
  // A heap of its own under the same memory limit; compiling runs no code.
  HeapState heap;
  heap.limit = memoryLimit();
  heap.total = &memoryTotal();
  duk_context *ctx = duk_create_heap(heapAlloc, heapRealloc, heapFree, &heap, nullptr);
  if (!ctx) throw std::bad_alloc();
  std::string error;
  if (duk_pcompile_lstring(ctx, 0, source.data(), source.size()) != 0)
    error = duk_safe_to_string(ctx, -1);
  duk_destroy_heap(ctx);
  return error;
}

ScriptHandle EcmaScriptBackend::load(X3DNode &scriptNode,
                                     const std::string &source,
                                     SaiContext &sai) {
  const Preludes &prelude = preludes(); // may throw: before there is a heap to free
  auto heap = std::make_unique<HeapState>();
  heap->limit = memoryLimit();
  heap->total = &memoryTotal();
  duk_context *ctx = duk_create_heap(heapAlloc, heapRealloc, heapFree,
                                     heap.get(), nullptr);
  if (!ctx) return kInvalidScriptHandle;

  ScriptHandle handle = impl_->nextHandle++;
  Entry &entry = impl_->entries[handle];
  entry = Entry{ctx, &scriptNode, &sai, std::move(heap), {}};

  bool ok = false;
  {
    // Stash the SaiContext for the SFNode marshalling helpers (pushNode /
    // extractNode), which run outside any Browser method, then install
    // Browser.
    const bool installed = protectedRun(ctx, "install", [&](duk_context *c) {
      duk_push_global_stash(c);
      duk_push_pointer(c, &sai);
      duk_put_prop_string(c, -2, kStashSaiKey);
      duk_pop(c);
      installBrowser(c, &entry);
      // Field-type constructors and prototypes (19777-1 clause 7).
      prelude.fieldTypes.run(c);
      duk_push_global_stash(c);
      duk_insert(c, -2);
      duk_put_prop_string(c, -2, kStashProtosKey);
      duk_pop(c);
      // Browser members built on the shared service table (clause 6).
      prelude.browser.run(c);
      duk_pop(c);
      duk_gc(c, 0); // frees the cycles that loading left, a tenth of the heap
      duk_push_global_stash(c);
      duk_get_global_string(c, "Browser");
      duk_get_prop_string(c, -1, browser::kNodeMethodsName);
      duk_put_prop_string(c, -3, kStashNodeMethodsKey);
      duk_del_prop_string(c, -1, browser::kNodeMethodsName);
      duk_pop_2(c);
      // Output author fields (outputOnly and inputOutput) become accessors
      // that remember an assignment and its place among the callback's
      // assignments. §29.2.4: an event is generated when the script assigns an
      // outputOnly field. A plain global stays defined after its first
      // assignment, so readback could not otherwise tell a fresh assignment
      // (always an event) from a value left from an earlier call (an event only
      // if changed in place).
      duk_push_global_object(c);
      const auto fields = sai.context().authorFields().authorFieldList(scriptNode);
      entry.heap->writes.enroll(*fields);
      for (std::size_t i = 0; i < fields->size(); ++i) {
        const FieldInfo &info = (*fields)[i];
        const bool outputOnly = info.access == AccessType::OutputOnly;
        if (!outputOnly && info.access != AccessType::InputOutput) continue;
        const std::string valueKey = outputFieldValueKey(info.x3dName);
        const auto &output = entry.outputs.try_emplace(info.x3dName, info.x3dName).first->second;
        duk_push_string(c, info.x3dName.c_str());
        duk_push_c_function(c, outputFieldGet, 0);
        duk_push_string(c, valueKey.c_str());
        duk_put_prop_string(c, -2, kOutputFieldKey);
        duk_push_c_function(c, outputFieldSet, 1);
        duk_push_string(c, valueKey.c_str());
        duk_put_prop_string(c, -2, kOutputFieldKey);
        duk_push_string(c, output.assignedKey.c_str());
        duk_put_prop_string(c, -2, kAssignedKey);
        duk_push_uint(c, static_cast<duk_uint_t>(i));
        duk_put_prop_string(c, -2, kFieldIndexKey);
        duk_def_prop(c, -4,
                     DUK_DEFPROP_HAVE_GETTER | DUK_DEFPROP_HAVE_SETTER |
                         DUK_DEFPROP_SET_ENUMERABLE |
                         DUK_DEFPROP_SET_CONFIGURABLE);
        // Until the script assigns it, an outputOnly field reads as its type's
        // default, so `out[0] = x` or `out.multiply(...)` work on a fresh one.
        // An inputOutput field gets its value from seedAuthorGlobals.
        if (std::any v = outputOnly ? fieldTypeDefault(info.type) : std::any(); v.has_value()) {
          pushValue(c, v, info.type);
          duk_put_prop_string(c, -2, valueKey.c_str());
        }
      }
      duk_pop(c);
    });

    // Evaluate the source to define global functions. The top-level source runs
    // here too (outside protectedRun), so arm the active-clock bridge for it.
    if (installed) {
      // The top level gets a budget of its own. The setup above is not the
      // script's work, so a slow machine cannot fail the load there.
      // Scoped: a failed load frees the deadline with the entry below.
      ArmDeadline armed(&entry.heap->deadline, callBudget());
      ScopedActiveSai active(&sai);
      // Length-delimited: a NUL inside the source must not truncate it.
      if (duk_peval_lstring(ctx, source.data(), source.size()) != 0) {
        sai.printError("eval error: " + errorText(ctx) + "\n");
      } else {
        ok = true;
      }
      duk_pop(ctx);  // pop eval result / error
    }
  }
  if (!ok) {
    duk_destroy_heap(ctx);
    impl_->entries.erase(handle);
    return kInvalidScriptHandle;
  }
  return handle;
}

void EcmaScriptBackend::initialize(ScriptHandle handle) {
  Entry *e = impl_->entryFor(handle);
  if (!e) return;
  ArmDeadline armed(&e->heap->deadline, callBudget());
  // Seed author-field globals from their boxed initialValue before the
  // script's initialize() runs, so the script reads its authored defaults.
  seedAuthorGlobals(*e);
  callGlobalNoArgs(*e, "initialize");
  // initialize() may itself write outputOnly/inputOutput author fields (§29.2.3
  // permits it); read them back so an authored default emitted at init drives
  // any wired ROUTE (timestamp 0 = scene start).
  readbackAuthorGlobals(*e);
}

void EcmaScriptBackend::shutdown(ScriptHandle handle) {
  Entry *e = impl_->entryFor(handle);
  if (!e) return;
  {
    // Scoped: the deadline is freed with the entry below.
    ArmDeadline armed(&e->heap->deadline, callBudget());
    callGlobalNoArgs(*e, "shutdown");
  }
  duk_destroy_heap(e->ctx);
  impl_->entries.erase(handle);
}

void EcmaScriptBackend::retire(ScriptHandle handle) {
  Entry *e = impl_->entryFor(handle);
  if (!e) return;
  {
    ArmDeadline armed(&e->heap->deadline, callBudget());
    callGlobalNoArgs(*e, "shutdown");
    // §29.2.3: outputs written by shutdown() are sent like any handler's.
    readbackAuthorGlobals(*e);
  }
  duk_destroy_heap(e->ctx);
  impl_->entries.erase(handle);
}

void EcmaScriptBackend::prepareEvents(ScriptHandle handle, double now) {
  Entry *e = impl_->entryFor(handle);
  if (!e) return;
  ArmDeadline armed(&e->heap->deadline, callBudget());
  if (callGlobal(e->ctx, "prepareEvents", "prepareEvents", 1,
                 [now](duk_context *c) { duk_push_number(c, now); }))
    e->unread = true;

  // §29.2.5: prepareEvents may "generate events to be handled by the X3D
  // browser's normal event processing sequence" — read back any author
  // outputOnly/inputOutput global the script wrote and emit it into the cascade,
  // exactly as invoke() does for an eventIn handler. Without this a Script that
  // emits via JS globals from prepareEvents (the common, directOutput=FALSE
  // pattern) produces no events at all.
  readbackAuthorGlobals(*e);
}

void EcmaScriptBackend::invoke(ScriptHandle handle,
                               const std::string &eventName,
                               const std::any &value,
                               X3DFieldType type,
                               double timestamp) {
  Entry *e = impl_->entryFor(handle);
  if (!e) return;
  ArmDeadline armed(&e->heap->deadline, callBudget());
  if (callGlobal(e->ctx, "handler '" + eventName + "'", eventName.c_str(), 2,
                 [&](duk_context *c) {
                   pushValue(c, value, type);      // arg 0: the field value
                   duk_push_number(c, timestamp);  // arg 1: the timestamp (SFTime)
                 }))
    e->unread = true;

  // After the handler runs, read any author outputOnly/inputOutput field
  // the script wrote back into the store and emit it as a cascade event carrying
  // the triggering timestamp (so it fans out along ROUTEs from the author field).
  readbackAuthorGlobals(*e);
}

void EcmaScriptBackend::eventsProcessed(ScriptHandle handle, double /*timestamp*/) {
  Entry *e = impl_->entryFor(handle);
  if (!e) return;
  ArmDeadline armed(&e->heap->deadline, callBudget());
  callGlobalNoArgs(*e, "eventsProcessed");
  // §29.2.4: events generated from eventsProcessed() enter the cascade with the
  // timestamp of the last event processed — read back any author
  // outputOnly/inputOutput global the script wrote, exactly as invoke() does.
  readbackAuthorGlobals(*e);
}

// updateField(): an inputOutput author field was written from outside the
// script -- refresh its JS global (ScriptEngine::updateField).

void EcmaScriptBackend::updateField(ScriptHandle handle, const std::string &name,
                                    const std::any &value, X3DFieldType type) {
  Entry *e = impl_->entryFor(handle);
  if (!e || !value.has_value()) return;
  ArmDeadline armed(&e->heap->deadline, callBudget());
  // Protected: the script may have made this global a throwing accessor.
  e->unread = true;
  const FieldWriteOrder::Pause pause(e->heap->writes);
  protectedRun(e->ctx, "update of '" + name + "'", [&](duk_context *c) {
    pushValue(c, value, type);
    duk_put_global_string(c, name.c_str());
  });
}

// Private helpers.



// seedAuthorGlobals(): boxed initialValue -> JS global, per readable author
// field. Pushes initializeOnly/inputOutput defaults so the script reads them.

namespace {

void seedAuthorGlobals(Entry &e) {
  duk_context *ctx = e.ctx;
  const auto fields = e.sai->context().authorFields().authorFieldList(*e.node);
  const FieldWriteOrder::Pause pause(e.heap->writes);
  for (const FieldInfo &info : *fields) {
    // Only fields with a persistent value (initializeOnly/inputOutput) seed a
    // global; inputOnly/outputOnly carry no initial value. isReadable() == has
    // a get thunk, which the store synthesizes exactly for those two accesses.
    if (!info.isReadable() || !info.get) continue;
    if (info.access == AccessType::OutputOnly) continue;  // seeded at load
    std::any v = info.get(*e.node);
    // A field declared without a value holds its type's default (ISO 19775-1 §5).
    if (!v.has_value()) v = fieldTypeDefault(info.type);
    if (!v.has_value()) continue;
    // Protected: the script's top level may already have made this global a
    // throwing accessor.
    protectedRun(ctx, "seed of '" + info.x3dName + "'", [&](duk_context *c) {
      pushValue(c, v, info.type);
      duk_put_global_string(c, info.x3dName.c_str());
    });
  }
}

// readbackAuthorGlobals(): JS global -> store + cascade event, per readable
// author field (outputOnly/inputOutput) the script defined, in the order of the
// first assignment to each. A field changed only in place (`out.x = 1`) follows
// them, in declaration order. Does nothing when
// no script code ran since the last readback: a Script without prepareEvents()
// or eventsProcessed() pays for neither.

void readbackAuthorGlobals(Entry &e) {
  if (!e.unread) return;
  e.unread = false;
  duk_context *ctx = e.ctx;
  const auto fields = e.sai->context().authorFields().authorFieldList(*e.node);
  e.heap->writes.take(*fields, [&](std::size_t i) {
    const FieldInfo &info = (*fields)[i];
    // Read back only fields the script may emit: outputOnly + inputOutput.
    // initializeOnly is readable too, but it has no output: reading it here
    // would convert (possibly large) arrays and run script getters after
    // every callback for nothing.
    if (info.access != AccessType::OutputOnly && info.access != AccessType::InputOutput) return;
    // Read the global and convert it under protection: the value may be an
    // accessor, carry a toJSON, or be a Proxy, and any of those can throw. A
    // throw drops this field's event for this callback (logged), nothing else.
    Entry::OutputState *output = nullptr;
    std::any prev;
    if (info.access == AccessType::OutputOnly) {
      output = &e.outputs.try_emplace(info.x3dName, info.x3dName).first->second;
    } else {
      prev = e.sai->context().authorFields().getValue(*e.node, info.x3dName);
      if (!prev.has_value()) prev = fieldTypeDefault(info.type);
    }
    std::any value;
    const bool read = protectedRun(ctx, "readback of '" + info.x3dName + "'",
                                   [&](duk_context *c) {
      // outputOnly: an assignment since the last readback always emits, even
      // with the same value (§29.2.4 / ISO 19777-1). Without one, the field
      // emits only if the script changed it in place (`out.x = 1`,
      // `out[0] = 1`), so a value assigned on an earlier call is not re-sent.
      // The flag is cleared only once the value has been read and converted:
      // a throw there leaves the assignment pending for the next readback.
      bool assigned = false;
      if (output) {
        duk_push_global_object(c);
        duk_get_prop_string(c, -1, output->assignedKey.c_str());
        if (duk_is_boolean(c, -1))
          assigned = duk_get_boolean(c, -1) != 0;
        duk_pop_2(c);
      }
      auto clearAssigned = [&] {
        if (!assigned) return;
        duk_push_global_object(c);
        duk_push_false(c);
        duk_put_prop_string(c, -2, output->assignedKey.c_str());
        duk_pop(c);
      };
      duk_get_global_string(c, info.x3dName.c_str());
      if (duk_is_undefined(c, -1)) {  // never defined / never assigned
        clearAssigned();
        return;
      }
      // Otherwise suppress a no-op re-emit: for inputOutput the JS global is
      // an echo of the value the field already holds; for an unassigned
      // outputOnly it is the value last emitted.
      // Compare in the field's own type (a script number is a double, an
      // SFFloat component a float) and as values, not JSON text: JSON writes
      // every node as {} and NaN/Infinity as null.
      std::any current = toValue(c, -1, info.type);
      clearAssigned();
      if (output) {
        if (!current.has_value()) return;
        if (!assigned) {
          const bool unchanged = output->lastValue.has_value()
              ? sameFieldValue(info.type, current, output->lastValue)
              : sameFieldValue(info.type, current, fieldTypeDefault(info.type));
          if (unchanged) return;
        }
        output->lastValue = current;
      } else if (prev.has_value() &&
                 (!current.has_value() || sameFieldValue(info.type, current, prev))) {
        return;
      }
      value = std::move(current);
    });
    if (!read) e.unread = true;  // tried again at the next readback
    if (!value.has_value()) return;
    // Output-only readback is published by the cascade when it admits the
    // event. The JS global already holds the script's own assigned value.
    try {
      e.sai->chargeOwnField(info.x3dName, value);
    } catch (const std::length_error &error) {
      e.unread = true;
      e.sai->printError("readback of '" + info.x3dName + "' error: " + error.what() + "\n");
      return;
    }
    if (!output)
      e.sai->context().authorFields().setValue(*e.node, info.x3dName, value);
    e.sai->setField(e.node, info.x3dName, std::move(value));
  });
}

void callGlobalNoArgs(Entry &e, const char *fnName) {
  if (callGlobal(e.ctx, fnName, fnName, 0, [](duk_context *) {})) e.unread = true;
}

} // namespace

} // namespace x3d::runtime

// Duktape's exec-timeout hook (DUK_USE_EXEC_TIMEOUT_CHECK in duk_config.h). The
// heap udata is the script's HeapState (see EcmaScriptBackend::load).
extern "C" int x3d_duk_exec_timeout_check(void *udata) {
  const auto *h =
      static_cast<const x3d::runtime::ecmascript::HeapState *>(udata);
  return h && h->deadline.armed &&
         std::chrono::steady_clock::now() >= h->deadline.at;
}
