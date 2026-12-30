// Internal command entry points and shared CLI helpers.
#ifndef X3D_CLI_DETAIL_HPP
#define X3D_CLI_DETAIL_HPP

#include <functional>
#include <string>
#include <vector>

namespace x3d::runtime {
class X3DDocument;
}

namespace x3d::runtime::importer {
class BackendRegistry;
struct ImportReport;
using InlineObserver = std::function<void(const std::string &path, const X3DDocument &document,
                                          const ImportReport *import)>;
}

namespace x3d::codec {
using ProtoFileObserver =
    std::function<void(const std::string &path, const runtime::X3DDocument &document)>;
}

namespace x3d::cli {

int cmdConvert(const std::vector<std::string> &args);
int cmdValidate(const std::vector<std::string> &args);
int cmdExtract(const std::vector<std::string> &args);
int cmdImport(const std::vector<std::string> &args);
int cmdCanonicalize(const std::vector<std::string> &args);
int cmdSim(const std::vector<std::string> &args);
int cmdRun(const std::vector<std::string> &args);
int cmdRender(const std::vector<std::string> &args);
int cmdView(const std::vector<std::string> &args);

namespace detail {

std::string toLower(std::string s);
std::string ext(const std::string &path);

enum class OutFmt { XML, ClassicVRML, VRML97, JSON, Unknown };

OutFmt fmtFromExt(const std::string &e);
OutFmt fmtFromFlag(const std::string &f);

runtime::importer::BackendRegistry importBackends();
/// `onInline` sees each file that an Inline loads (importer::InlineObserver),
/// `onProto` each that an EXTERNPROTO loads, from an inlined file too.
runtime::X3DDocument parseInput(const std::string &path,
                                const runtime::importer::InlineObserver &onInline = {},
                                const codec::ProtoFileObserver &onProto = {});
/// parseInput() with a command's error text: names the path, and says when
/// there is no such file or it is a directory.
runtime::X3DDocument loadInput(const std::string &path,
                               const runtime::importer::InlineObserver &onInline = {},
                               const codec::ProtoFileObserver &onProto = {});
std::string validateJson(const std::string &path);

void writeOutput(const std::string &out, const std::string &content);
bool flushStdout();
bool stdoutIsTerminal();
std::string escapeString(const std::string &s);

} // namespace detail
} // namespace x3d::cli

#endif
