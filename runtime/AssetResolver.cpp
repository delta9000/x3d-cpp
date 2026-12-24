#include "AssetResolver.hpp"

namespace x3d::runtime::extract {

namespace {
thread_local std::uint64_t currentRefresh = 0;
} // namespace

RefreshScope::RefreshScope(std::uint64_t refresh) : outer_(std::exchange(currentRefresh, refresh)) {}
RefreshScope::~RefreshScope() { currentRefresh = outer_; }
std::uint64_t RefreshScope::current() { return currentRefresh; }

} // namespace x3d::runtime::extract
