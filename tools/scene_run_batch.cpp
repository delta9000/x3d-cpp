#include "scene_run_detail.hpp"

#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

namespace x3d::scene_run::detail {

// Batch input is one path pair per line. Double-quote paths containing spaces,
// and escape double quotes and backslashes within quoted paths with a backslash.
// Each output line is JSON with either a "result" or a "status" and "error".
int runBatch() {
  const auto fail = [](int status, const std::string &error) {
    std::cout << "{\"format\":" << kFormat << ",\"status\":" << status << ",\"error\":" << jstr(error)
              << '}' << std::endl;
  };
  for (std::string line; std::getline(std::cin, line);) {
    std::istringstream request(line);
    std::string scene, scenario, extra;
    if (!(request >> std::quoted(scene) >> std::quoted(scenario)) || request >> extra) {
      fail(1, "expected a scene and a scenario path");
      continue;
    }
    std::string result;
    std::ostringstream errors;
    const int status = runRequest(scene, scenario, result, errors);
    if (status) {
      fail(status, errors.str());
    } else {
      std::erase(result, '\n');
      std::cout << "{\"result\":" << result << '}' << std::endl;
    }
  }
  return std::cin.bad() || !std::cout ? 2 : 0;
}

} // namespace x3d::scene_run::detail
