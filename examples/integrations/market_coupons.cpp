// A market issues bilingual discount coupons. Right-to-left editions have
// the tear-off stub on the left. Hold any batch without a matching caption.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <exception>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;

int main() try {
  auto master = sdk::parseDocument(R"(<X3D profile="Full" version="4.0">
    <head>
      <meta name="title" content="Fruit &amp; veg" lang="en" dir="ltr"/>
      <meta name="title" content="فاكهة وخضار" lang="ar" dir="rtl"/>
    </head><Scene><WorldInfo title="Saturday market"/></Scene></X3D>)",
                                   sdk::Encoding::XML);
  const auto run = [](const sdk::X3DDocument &art) {
    struct Count {
      int left = 0, right = 0, held = 0;
    } tally;
    const std::map<std::string, int> batches{
        {"ar", 75}, {"en", 180}, {"fr", 30}};
    for (const auto &batch : batches) {
      const int count = batch.second;
      const auto caption =
          std::ranges::find_if(art.head.meta, [&](const auto &m) {
            return m.name == "title" && m.lang == batch.first &&
                   !m.content.empty();
          });
      if (caption == art.head.meta.end())
        tally.held += count;
      else if (caption->dir == "rtl")
        tally.left += count;
      else if (caption->dir == "ltr")
        tally.right += count;
      else
        tally.held += count;
    }
    return tally;
  };
  // Keep the ClassicVRML header while stripping comment lines.
  const auto vrml = sdk::VrmlWriter{}.writeDocument(master);
  std::istringstream lines(vrml);
  std::string line, stripped;
  while (std::getline(lines, line))
    if (!line.starts_with('#') || line.starts_with("#X3D"))
      stripped += line + "\n";
  const auto intact = sdk::parseDocument(vrml, sdk::Encoding::ClassicVRML);
  const auto packed = sdk::parseDocument(stripped, sdk::Encoding::ClassicVRML);
  const auto good = run(intact), bad = run(packed);
  std::cout << good.left << " left stubs, " << good.right << " right stubs, "
            << good.held << " held, " << bad.held
            << " held after stripping comments\n";
  if (good.left != 75 || good.right != 180 || good.held != 30 ||
      bad.held != 285 || packed.head.meta.size() != 2 ||
      !packed.head.meta.at(1).lang.empty() ||
      !packed.head.meta.at(1).dir.empty() ||
      packed.head.meta.at(1).content != intact.head.meta.at(1).content ||
      intact.head.meta.at(0).content != "Fruit & veg" ||
      intact.head.meta.at(1).content != "فاكهة وخضار")
    throw std::runtime_error("incorrect coupon dispatch");
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << '\n';
  return 1;
}
