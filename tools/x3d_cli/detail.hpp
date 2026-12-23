// Internal command entry points and shared CLI helpers.
#ifndef X3D_CLI_DETAIL_HPP
#define X3D_CLI_DETAIL_HPP

#include <string>
#include <string_view>
#include <vector>

namespace x3d::runtime {
class X3DDocument;
}

namespace x3d::runtime::importer {
class BackendRegistry;
}

namespace x3d::cli {

int cmdConvert(const std::vector<std::string> &args);
int cmdValidate(const std::vector<std::string> &args);
int cmdExtract(const std::vector<std::string> &args);
int cmdImport(const std::vector<std::string> &args);
int cmdCanonicalize(const std::vector<std::string> &args);
int cmdSim(const std::vector<std::string> &args);
int cmdRun(const std::vector<std::string> &args);
int cmdView(const std::vector<std::string> &args);

namespace detail {

std::string toLower(std::string s);
std::string ext(const std::string &path);

enum class OutFmt { XML, ClassicVRML, VRML97, JSON, Unknown };

OutFmt fmtFromExt(const std::string &e);
OutFmt fmtFromFlag(const std::string &f);

runtime::importer::BackendRegistry importBackends();
runtime::X3DDocument parseInput(const std::string &path);
std::string validateJson(const std::string &path);

void writeOutput(const std::string &out, const std::string &content);
std::string printable(std::string_view s);
bool flushStdout();
bool stdoutIsTerminal();
void surfaceWarnings(const runtime::X3DDocument &doc);
std::string escapeString(const std::string &s);

} // namespace detail
} // namespace x3d::cli

#endif
