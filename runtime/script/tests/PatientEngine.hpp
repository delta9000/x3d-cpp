#pragma once
// Script engines for tests that do not test the call budget.

#include "ScriptEngine.hpp"

#include <chrono>
#include <memory>

namespace x3d::test {

/// The default call budget is 2 s of wall-clock time, so a machine that stalls
/// can end a correct Script. This one only ends a Script that hangs.
inline constexpr std::chrono::milliseconds kPatientCallBudget{60000};

template <class Engine> std::shared_ptr<Engine> makePatientEngine() {
  auto engine = std::make_shared<Engine>();
  engine->setCallBudget(kPatientCallBudget);
  return engine;
}

} // namespace x3d::test
