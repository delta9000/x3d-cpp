// runtime/io/tests/file_resolver_test.cpp
// FileResolver backend — -confined local-file AssetResolver.
// Hermetic + offline; uses committed fixtures only.
#include "doctest/doctest.h"
#include "io/file/FileResolver.hpp"

#include <fstream>
#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#endif

using namespace x3d::runtime;
using x3d::runtime::extract::AssetKind;

TEST_CASE("FileResolver: confined existing file is Ready, others Failed") {
  auto r = io::file::makeFileResolver(FIXTURES_DIR);
  CHECK(r("f1.bin", AssetKind::Texture).ready());
  CHECK(r("missing.bin", AssetKind::Texture).failed());
  CHECK(r("../escape.bin", AssetKind::Texture).failed());
  CHECK(r("/etc/hostname", AssetKind::Texture).failed());
  CHECK(r("https://example.com/x", AssetKind::Texture).failed());
  CHECK(r("f1.bin#frag", AssetKind::Texture).ready());
  CHECK_FALSE(r("f1.bin", AssetKind::Texture).pending());
}

TEST_CASE("FileResolver: explicit local file URIs stay inside the confinement root") {
  const auto dir = std::filesystem::path(FIXTURES_DIR);
  auto path = (dir / "f1.bin").generic_string();
  if (!path.starts_with('/')) path.insert(path.begin(), '/');
  const auto resolve = io::file::makeFileResolver(dir.string());
  const auto file = resolve("file://" + path, AssetKind::Texture);
  REQUIRE(file.ready());
  CHECK(file.bytes == resolve("f1.bin", AssetKind::Texture).bytes);
  CHECK(resolve("FILE://LOCALHOST" + path, AssetKind::Inline).ready());
  CHECK(resolve("file://" + path.substr(0, path.size() - 6) + "f%31.bin", AssetKind::Texture).ready());
  CHECK(resolve("file://" + path + "#fragment", AssetKind::ExternProto).ready());
  CHECK(resolve("file://remote.invalid" + path, AssetKind::Texture).failed());
  CHECK(resolve("file://" + path + "%00", AssetKind::Texture).failed());
  CHECK(resolve("file://" + path + "%", AssetKind::Texture).failed());
  CHECK(resolve((dir / "f1.bin").string(), AssetKind::Texture).failed());

  const auto otherRoot = io::file::makeFileResolver((dir / "texture").string());
  CHECK(otherRoot("file://" + path, AssetKind::Texture).failed());
  CHECK(otherRoot("file://" + path.substr(0, path.size() - 6) +
                  "texture/%2e%2e/f1.bin", AssetKind::Texture).failed());
}

TEST_CASE("FileResolver: UTF-8 names open the files they spell on every platform") {
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / u8"x3d_sc\u00e8ne_\u65e5\u672c";
  fs::remove_all(dir);
  fs::create_directories(dir);
  std::ofstream(dir / u8"\u00e9t\u00e9.x3d")
      << "<X3D profile='Immersive' version='4.0'><Scene><Inline url='\"\xe6\xa3\xae.x3d\"'/></Scene></X3D>";
  std::ofstream(dir / u8"\u68ee.x3d")
      << "<X3D profile='Immersive' version='4.0'><Scene><Group DEF='Forest'/></Scene></X3D>";
  const std::string root = pathText(dir);

  const auto document = x3d::codec::parseFile(root + "/\xc3\xa9t\xc3\xa9.x3d");
  CHECK(document.protoWarnings.empty());
  CHECK(document.scene.expandedInlineScenes.size() == 1);

  const auto resolve = io::file::makeFileResolver(root);
  const auto forest = resolve("\xe6\xa3\xae.x3d", AssetKind::Inline);
  REQUIRE(forest.ready());
  CHECK(resolve("\xe6\xa3\xaf.x3d", AssetKind::Inline).failed());
  CHECK(io::file::makeFileDocumentResolver(root)(genericPathText(dir / u8"\u68ee.x3d"), AssetKind::Inline).bytes ==
        forest.bytes);
  // Bytes that are not UTF-8 name no file here, and do not throw.
  CHECK(resolve("\xff\xfe.x3d", AssetKind::Inline).failed());
  fs::remove_all(dir);
}

TEST_CASE("FileResolver: a file over the limit is Failed, not read") {
  const auto size = std::filesystem::file_size(std::filesystem::path(FIXTURES_DIR) / "f1.bin");
  CHECK(io::file::makeFileResolver(FIXTURES_DIR, size)("f1.bin", AssetKind::Texture).bytes.size() == size);
  CHECK(io::file::makeFileResolver(FIXTURES_DIR, size - 1)("f1.bin", AssetKind::Texture).failed());
  CHECK(io::file::makeFileDocumentResolver(FIXTURES_DIR, size - 1)(
            std::string(FIXTURES_DIR) + "/f1.bin", AssetKind::Inline).failed());
  extract::ResourceRequest request;
  request.url = "f1.bin";
  CHECK(io::file::makeFileResourceResolver(FIXTURES_DIR)(request).ready());
  CHECK(io::file::makeFileResourceResolver(FIXTURES_DIR, size - 1)(request).failed());
}

#ifndef _WIN32
TEST_CASE("Local urls skip a named pipe instead of waiting for a writer") {
  const auto dir = std::filesystem::temp_directory_path() / ("x3d_pipe_" + std::to_string(::getpid()));
  std::filesystem::create_directories(dir);
  REQUIRE(::mkfifo((dir / "pipe.x3d").c_str(), 0600) == 0);
  CHECK(io::file::makeFileResolver(dir.string())("pipe.x3d", AssetKind::Script).failed());
  std::ofstream(dir / "scene.x3d") << "<X3D profile='Full' version='4.0'><Scene>"
      "<ExternProtoDeclare name='P' url='\"pipe.x3d#P\"'/><Inline url='\"pipe.x3d\"'/>"
      "<ProtoInstance name='P'/></Scene></X3D>";
  const auto doc = x3d::codec::parseFile((dir / "scene.x3d").string());
  CHECK(doc.inlineWarnings.size() == 1);
  std::filesystem::remove_all(dir);
}
#endif
