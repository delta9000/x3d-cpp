// gen_splat_fixtures.cpp — wrote the files beside it with the reference SPZ
// library (github.com/nianticlabs/spz at 467602e), so the reader is tested
// against another encoder. truth.f32 holds the source values of 24 splats in
// X3D axes, column after column: centres, log scales, rotations (x y z w),
// opacity logits, degree 0 and degree 1 to 3 coefficients. The compressed .ply
// is @playcanvas/splat-transform 3.13.1's conversion of degree3.ply.
//
//   g++ -std=c++20 -DSPZ_BUILD_EXTENSIONS -I$SPZ/src/cc -I$SPZ/extensions/cc gen_splat_fixtures.cpp
//       $SPZ/src/cc/*.cc $SPZ/extensions/cc/*.cc -lz -lzstd -lpthread && ./a.out <directory>
#include "load-spz.h"
#include "coordinate-system-adobe.h"
#include <fstream>
#include <random>
#include <sstream>
#include <cmath>
using namespace spz;
int main(int, char **v) {
  std::string dir = v[1];
  const int n = 24;
  std::mt19937 g(7); std::normal_distribution<float> N; std::uniform_real_distribution<float> U(-1, 1);
  GaussianCloud s; s.numPoints = n; s.shDegree = 4;
  for (int i = 0; i < n; ++i) {
    for (int k = 0; k < 3; ++k) s.positions.push_back(U(g) * 4), s.scales.push_back(-4 + 2 * U(g)), s.colors.push_back(U(g));
    float q[4], l = 0; for (float &x : q) x = N(g), l += x * x;
    q[i % 4] = std::copysign(3.f, q[i % 4]); l = 0; for (float x : q) l += x * x;
    for (float x : q) s.rotations.push_back(x / std::sqrt(l) * (q[3] < 0 ? -1 : 1));
    s.alphas.push_back(3 * U(g)); for (int k = 0; k < 72; ++k) s.sh.push_back(U(g) * 0.6f);
  }
  auto cut = [&](int d) { GaussianCloud r = s; r.shDegree = d; r.sh.clear(); int m = d * (d + 2) * 3;
    for (int i = 0; i < n; ++i) r.sh.insert(r.sh.end(), s.sh.begin() + i * 72, s.sh.begin() + i * 72 + m); return r; };
  auto d3 = cut(3);
  { std::ofstream t(dir + "/truth.f32", std::ios::binary);
    auto w = [&](const std::vector<float> &a) { t.write((const char *)a.data(), a.size() * 4); };
    w(d3.positions); w(d3.scales); w(d3.rotations); w(d3.alphas); w(d3.colors); w(d3.sh); }
  PackOptions o; o.from = CoordinateSystem::RUB; o.sh1Bits = o.shRestBits = 8;
  saveSplatToPly(d3, o, dir + "/degree3.ply");
  auto save = [&](const GaussianCloud &k, int ver, const char *name) { o.version = ver; if (!saveSpz(k, o, dir + "/" + name)) printf("FAIL %s\n", name); };
  save(cut(1), 2, "v2_degree1.spz"); save(d3, 3, "v3_degree3.spz"); save(s, 4, "v4_degree4.spz"); save(cut(0), 4, "v4_degree0.spz");
  auto e = d3; auto ext = std::make_shared<SpzExtensionCoordinateSystemAdobe>(); ext->coordinateSystem = CoordinateSystem::RFU;
  e.extensions.push_back(ext); save(e, 4, "v4_rfu.spz");

  // Nothing writes version 1 any more: version 2 with half-float centres.
  auto p = loadSpzPacked(dir + "/v2_degree1.spz"); p.version = 1; p.positions.clear();
  for (float x : s.positions) { _Float16 h = x; auto *b = (uint8_t *)&h; p.positions.insert(p.positions.end(), b, b + 2); }
  std::ostringstream raw; serializePackedGaussians(p, &raw); std::vector<uint8_t> z; auto r = raw.str();
  compressGzipped((const uint8_t *)r.data(), r.size(), &z);
  std::ofstream(dir + "/v1_degree1.spz", std::ios::binary).write((const char *)z.data(), z.size());
}
