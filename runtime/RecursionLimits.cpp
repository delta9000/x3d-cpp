#include "RecursionLimits.hpp"
#include "OperationBudget.hpp"

#include <string>

namespace x3d {

bool Budget::active() const { return deadline.has_value() || cancel != nullptr; }

bool Budget::stopped() const {
  return (cancel && cancel->load(std::memory_order_relaxed)) ||
         (deadline && std::chrono::steady_clock::now() >= *deadline);
}

void Budget::check(const char *where) const {
  if (!active()) return;
  if (cancel && cancel->load(std::memory_order_relaxed))
    throw OperationCancelled(std::string(where) + ": cancelled");
  if (deadline && std::chrono::steady_clock::now() >= *deadline)
    throw OperationCancelled(std::string(where) + ": deadline passed");
}

NestingGuard::NestingGuard(std::size_t &d, const char *what) : depth(d) {
  if (depth >= kMaxNestingDepth)
    throw std::runtime_error(std::string(what) + ": nesting too deep (>" +
                             std::to_string(kMaxNestingDepth) + ")");
  ++depth;
}

NestingGuard::~NestingGuard() { --depth; }

WalkBudget::WalkBudget(std::size_t cap, const Budget *budget)
    : remaining(cap), stop(budget && budget->active() ? budget : nullptr) {}

bool WalkBudget::spend() {
  if (stop) stop->check("walk");
  if (remaining == 0) {
    tripped = true;
    return false;
  }
  --remaining;
  return true;
}

} // namespace x3d
