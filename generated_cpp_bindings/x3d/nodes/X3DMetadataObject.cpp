#include "x3d/nodes/X3DMetadataObject.hpp"

#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

X3DMetadataObject::X3DMetadataObject() noexcept : _name{}, _reference{} {}

X3DMetadataObject::~X3DMetadataObject() = default;

void X3DMetadataObject::setName(const SFString &value) { _name = value; }

void X3DMetadataObject::setName(SFString &&value) { _name = std::move(value); }

void X3DMetadataObject::setReference(const SFString &value) {
  _reference = value;
}

void X3DMetadataObject::setReference(SFString &&value) {
  _reference = std::move(value);
}

} // namespace x3d::nodes
