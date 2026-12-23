// libFuzzer harness for the binary asset decoders and importers: DDS, NRRD,
// DICOM and .vol volume/texture decoders, WAV, and the glTF/GLB and BVH
// importers through importFile (emit included, textures off), and .spz and .ply
// Gaussian splats.
// The first byte selects the decoder; the rest is the file.
// Decode failures and import exceptions are expected; crashes and sanitizer
// reports are failures.

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <new>
#include <string>
#include <system_error>
#include <unistd.h>
#include <vector>

#include "AssetImport.hpp"
#include "DdsDecode.hpp"
#include "DicomDecode.hpp"
#include "NrrdDecode.hpp"
#include "VolDecode.hpp"
#include "WavDecoder.hpp"

namespace {

// Importers read files; each fuzz process writes one scratch file of its own.
void importBytes(const std::uint8_t *data, std::size_t size, const char *extension) {
  static const std::string dir = [] {
    auto d = std::filesystem::temp_directory_path() / ("x3d_decode_fuzz_" + std::to_string(getpid()));
    std::filesystem::create_directories(d);
    return d.string();
  }();
  const std::string path = dir + "/input" + extension;
  if (FILE *f = std::fopen(path.c_str(), "wb")) {
    if (size != 0) std::fwrite(data, 1, size, f);
    std::fclose(f);
  } else {
    return;
  }
  x3d::runtime::importer::ImportOptions options;
  options.textures = false;
  options.outputPath = dir + "/out.x3d";
  try {
    auto result = x3d::runtime::importer::importFile(path, options);
    (void)result.document.scene.rootNodes.size();
  } catch (const std::bad_alloc &) {
    throw;
  } catch (const std::exception &) {
  }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size) {
  if (size == 0) return 0;
  const std::uint8_t *b = data + 1;
  const std::size_t n = size - 1;
  namespace io = x3d::runtime::io;
  try {
  switch (data[0] % 10) {
  case 0: (void)io::dds::decodeDds(b, n); break;
  case 1: (void)io::nrrd::decodeNrrd(b, n); break;
  case 2: (void)io::dicom::decodeDicom(b, n); break;
  case 3: (void)io::vol::decodeVol(b, n); break;
  case 4: (void)io::wav::decodeWav(std::vector<std::uint8_t>(b, b + n)); break;
  case 5: importBytes(b, n, ".glb"); break;
  case 6: importBytes(b, n, ".gltf"); break;
  case 7: importBytes(b, n, ".bvh"); break;
  case 8: (void)x3d::runtime::importer::importSplats({b, n}, "input.spz"); break;
  case 9: importBytes(b, n, ".ply"); break;
  }
  } catch (const std::bad_alloc &) {
    throw;
  } catch (const std::exception &) {
  }
  return 0;
}
