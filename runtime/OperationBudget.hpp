// Deadlines and cancellation for operations that accept a caller's budget.
#ifndef X3D_RUNTIME_OPERATION_BUDGET_HPP
#define X3D_RUNTIME_OPERATION_BUDGET_HPP

#include "RecursionLimits.hpp"

#include <atomic>
#include <chrono>
#include <optional>

namespace x3d {

/// Caller-owned stop conditions. Both are optional; an empty Budget never
/// stops anything. The flag is read with relaxed loads and may be set from any
/// thread; the deadline is read on the steady clock.
struct Budget {
  std::optional<std::chrono::steady_clock::time_point> deadline;
  const std::atomic<bool> *cancel = nullptr;

  bool active() const;
  bool stopped() const;
  /// Throw OperationCancelled naming `where` when the budget is stopped.
  void check(const char *where) const;
};

} // namespace x3d

#endif // X3D_RUNTIME_OPERATION_BUDGET_HPP
