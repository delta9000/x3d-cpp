// UsdTestScene.hpp — USDA files for the USD tests, written to a directory of
// their own.
#ifndef X3D_RUNTIME_IMPORT_TESTS_USDTESTSCENE_HPP
#define X3D_RUNTIME_IMPORT_TESTS_USDTESTSCENE_HPP

#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace usdtest {

/// A directory of USDA files, removed at the end of the test.
struct TempScene {
  std::filesystem::path dir = std::filesystem::temp_directory_path() / "x3d_usd_source_test";
  TempScene() {
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir / "model");
  }
  ~TempScene() { std::filesystem::remove_all(dir); }
  std::string file(const std::string &name, const std::string &body, const std::string &meta = "defaultPrim = \"R\"") {
    const std::string path = (dir / "model" / name).string();
    std::ofstream(path, std::ios::binary) << "#usda 1.0\n(\n" << meta << "\n)\n" << body << "\n";
    return path;
  }
};
inline std::string repeated(std::string_view s, int n) {
  std::string out;
  for (int i = 0; i < n; ++i) out += s;
  return out;
}
inline const std::string kTriangle = "point3f[] points=[(0,0,0),(1,0,0),(0,1,0)]\n"
                              "int[] faceVertexCounts=[3]\nint[] faceVertexIndices=[0,1,2]\n";

} // namespace usdtest

#endif // X3D_RUNTIME_IMPORT_TESTS_USDTESTSCENE_HPP
