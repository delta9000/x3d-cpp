#include "FieldValue.hpp"

namespace x3d::runtime {

FieldValue::FieldValue(const FieldValue &) = default;
FieldValue::FieldValue(FieldValue &&) noexcept = default;
FieldValue &FieldValue::operator=(const FieldValue &) = default;
FieldValue &FieldValue::operator=(FieldValue &&) noexcept = default;
FieldValue::~FieldValue() = default;

} // namespace x3d::runtime
