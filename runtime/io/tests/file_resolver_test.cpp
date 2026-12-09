// runtime/io/tests/file_resolver_test.cpp
// FileResolver backend — -confined local-file AssetResolver.
// Hermetic + offline; uses committed fixtures only.
#include "doctest/doctest.h"
#include "io/file/FileResolver.hpp"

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
