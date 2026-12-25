// FieldWriteOrder.hpp — the order in which a script assigned its own output
// fields during one callback, kept by the field accessors of an ECMAScript
// backend and used by its readback.
#ifndef X3D_RUNTIME_SCRIPT_FIELD_WRITE_ORDER_HPP
#define X3D_RUNTIME_SCRIPT_FIELD_WRITE_ORDER_HPP

#include "x3d/core/X3DReflection.hpp"

#include <cstddef>
#include <vector>

namespace x3d::runtime {

class FieldWriteOrder {
public:
  /// Size the record for a script's fields. An accessor passes the index of its
  /// field in this list to wrote(). Fields declared later join the end.
  void enroll(const std::vector<x3d::core::FieldInfo> &fields) {
    written_.assign(fields.size(), false);
    order_.clear();
    order_.reserve(fields.size()); // wrote() runs inside the engine: no throw
  }

  /// The script assigned the field. Its first assignment sets its place.
  void wrote(std::size_t field) noexcept {
    if (paused_ || field >= written_.size() || written_[field]) return;
    written_[field] = true;
    order_.push_back(field);
  }

  /// While one lives, assignments are the runtime's own (seeding, updates).
  class Pause {
  public:
    explicit Pause(FieldWriteOrder &order) : order_(order) { order_.paused_ = true; }
    ~Pause() { order_.paused_ = false; }
    Pause(const Pause &) = delete;
    Pause &operator=(const Pause &) = delete;

  private:
    FieldWriteOrder &order_;
  };

  /// Forget the recorded writes and call `visit(index)` for each entry of
  /// `fields`: the assigned ones in the order of their first assignment, then
  /// the others as declared. A visit may run script code that assigns again;
  /// those writes belong to the next readback.
  template <class Visit>
  void take(const std::vector<x3d::core::FieldInfo> &fields, Visit visit) {
    std::vector<std::size_t> first;
    std::vector<bool> visited;
    if (!order_.empty()) {
      visited.resize(fields.size());
      first.reserve(order_.size());
      for (const std::size_t field : order_) {
        written_[field] = false;
        if (field >= fields.size()) continue;
        visited[field] = true;
        first.push_back(field);
      }
      order_.clear();
    }
    for (const std::size_t i : first) visit(i);
    for (std::size_t i = 0; i < fields.size(); ++i)
      if (visited.empty() || !visited[i]) visit(i);
  }

private:
  std::vector<bool> written_;
  std::vector<std::size_t> order_;
  bool paused_ = false;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_SCRIPT_FIELD_WRITE_ORDER_HPP
