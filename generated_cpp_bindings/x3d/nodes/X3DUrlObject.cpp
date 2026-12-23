#include "x3d/nodes/X3DUrlObject.hpp"

#include "x3d/core/X3DReflection.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

X3DUrlObject::X3DUrlObject() noexcept
    : _autoRefresh{getDefaultAutoRefresh()},
      _autoRefreshTimeLimit{getDefaultAutoRefreshTimeLimit()}, _description{},
      _load{getDefaultLoad()}, _url{} {}

X3DUrlObject::~X3DUrlObject() = default;

SFTime X3DUrlObject::getDefaultAutoRefresh() { return 0; }

void X3DUrlObject::validateAutoRefresh(const SFTime &value) {
  if (value < 0)
    throw std::out_of_range("autoRefresh must be at least 0");
}

void X3DUrlObject::setAutoRefresh(const SFTime &value) {
  validateAutoRefresh(value);
  setAutoRefreshUnchecked(value);
}

void X3DUrlObject::setAutoRefreshUnchecked(const SFTime &value) {
  _autoRefresh = value;
}

void X3DUrlObject::setAutoRefresh(SFTime &&value) {
  validateAutoRefresh(value);
  _autoRefresh = std::move(value);
}

SFTime X3DUrlObject::getDefaultAutoRefreshTimeLimit() { return 3600; }

void X3DUrlObject::validateAutoRefreshTimeLimit(const SFTime &value) {
  if (value < 0)
    throw std::out_of_range("autoRefreshTimeLimit must be at least 0");
}

void X3DUrlObject::setAutoRefreshTimeLimit(const SFTime &value) {
  validateAutoRefreshTimeLimit(value);
  setAutoRefreshTimeLimitUnchecked(value);
}

void X3DUrlObject::setAutoRefreshTimeLimitUnchecked(const SFTime &value) {
  _autoRefreshTimeLimit = value;
}

void X3DUrlObject::setAutoRefreshTimeLimit(SFTime &&value) {
  validateAutoRefreshTimeLimit(value);
  _autoRefreshTimeLimit = std::move(value);
}

void X3DUrlObject::setDescription(const SFString &value) {
  _description = value;
}

void X3DUrlObject::setDescription(SFString &&value) {
  _description = std::move(value);
}

SFBool X3DUrlObject::getDefaultLoad() { return true; }

void X3DUrlObject::setUrl(const MFString &value) { _url = value; }

void X3DUrlObject::setUrl(MFString &&value) { _url = std::move(value); }

void X3DUrlObject::checkRangesAutoRefresh(const SFTime &value,
                                          const std::string &nodeType,
                                          const std::string &defName,
                                          std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "autoRefresh",
        x3d::core::rangeDetail("autoRefresh", value, "must be at least 0")});
}

void X3DUrlObject::checkRangesAutoRefreshTimeLimit(
    const SFTime &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "autoRefreshTimeLimit",
                        x3d::core::rangeDetail("autoRefreshTimeLimit", value,
                                               "must be at least 0")});
}

} // namespace x3d::nodes
