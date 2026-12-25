// Duktape side of the ECMAScript backend: field-value marshalling (ISO/IEC
// 19777-1) and the per-heap state Duktape's allocator and timeout hooks read.
// Internal to EcmaScriptBackend.cpp and its tests; not installed.
#ifndef X3D_RUNTIME_ECMASCRIPT_MARSHAL_HPP
#define X3D_RUNTIME_ECMASCRIPT_MARSHAL_HPP

#include "FieldWriteOrder.hpp"
#include "ScriptEngine.hpp"
#include "x3d/core/X3DReflection.hpp"

// Duktape is compiled as plain C, so its declarations need C linkage.
extern "C" {
#include "vendor/duktape/duktape.h"
}

#include <any>
#include <chrono>
#include <cstddef>

namespace x3d::runtime::ecmascript {

/// Per-script deadline for one call into script code (ScriptEngine::callBudget()).
struct CallDeadline {
  bool armed = false;
  std::chrono::steady_clock::time_point at{};
};

/// Per-script heap state, passed to Duktape as the heap udata: the call
/// deadline, the output field assignments, and the byte counts of the counting
/// allocator that enforces ScriptEngine::memoryLimit() for this script alone.
struct HeapState {
  CallDeadline deadline;
  std::size_t used = 0;
  std::size_t limit = 0; ///< 0 = unlimited
  /// The engine-wide account (ScriptEngine::setTotalMemoryLimit).
  ScriptEngine::MemoryTotal *total = nullptr;
  FieldWriteOrder writes; ///< the output fields this callback assigned
};

/// Push a boxed field value onto the Duktape stack as its JS form. An empty
/// std::any pushes the type's JS zero/empty value.
void pushValue(duk_context *ctx, const std::any &value, x3d::core::X3DFieldType type);

/// Read the JS value at stack index `idx` back into a std::any boxed in the
/// concrete C++ type for `type` (empty only for an unsupported type).
std::any toValue(duk_context *ctx, duk_idx_t idx, x3d::core::X3DFieldType type);

} // namespace x3d::runtime::ecmascript

#endif // X3D_RUNTIME_ECMASCRIPT_MARSHAL_HPP
