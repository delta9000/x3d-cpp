#include "x3d/nodes/X3DUrlOutputObject.hpp"

#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

X3DUrlOutputObject::X3DUrlOutputObject() noexcept : _url{} {}

X3DUrlOutputObject::~X3DUrlOutputObject() = default;

void X3DUrlOutputObject::setUrl(const MFString &value) { _url = value; }

void X3DUrlOutputObject::setUrl(MFString &&value) { _url = std::move(value); }

} // namespace x3d::nodes
