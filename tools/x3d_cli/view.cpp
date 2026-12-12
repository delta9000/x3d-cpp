#include "detail.hpp"

#include "view.hpp"

namespace x3d::cli {

int cmdView(const std::vector<std::string> &args) { return x3d::view::run(args, detail::validateJson); }

} // namespace x3d::cli
