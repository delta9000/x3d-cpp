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
  for (std::string line; std::getline(std::cin, line);) {
    std::istringstream request(line);
    std::string scene, scenario, extra;
    if (!(request >> std::quoted(scene) >> std::quoted(scenario)) || request >> extra) {
      std::cout << "{\"status\":1,\"error\":\"expected a scene and a scenario path\"}"
                << std::endl;
      continue;
    }
    std::string result;
    std::ostringstream errors;
    const int status = runRequest(scene, scenario, result, errors);
    if (status) {
      std::cout << "{\"status\":" << status << ",\"error\":" << jstr(errors.str())
                << '}' << std::endl;
    } else {
      std::erase(result, '\n');
      std::cout << "{\"result\":" << result << '}' << std::endl;
    }
  }
  return std::cin.bad() || !std::cout ? 2 : 0;
}

} // namespace x3d::scene_run::detail
