// The seed corpus consists of the KTX2 files in tests/fixtures/texture/ktx2.
#include "Ktx2TextureResolver.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size) {
  (void)x3d::runtime::io::ktx2::decodeKtx2({data, size});
  return 0;
}
