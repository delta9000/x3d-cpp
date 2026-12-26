// Estimate silver content from three half-tonne samples on a section.
// The grade table uses compressed depths r/(1+r). Each byte is g/t.
#include "Texture3D.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
namespace ex = x3d::runtime::extract;
int main() {
  auto mine = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <Shape><Appearance><Material diffuseTextureMapping="assay">
   <PixelTexture3D containerField="diffuseTexture" image="1 1 1 4 10 20 40 80" repeatR="false"/>
 </Material>
 <MultiTextureTransform>
   <TextureTransform3D mapping="linear"/>
   <TextureTransformMatrix3D mapping="assay" matrix="1 0 0 0  0 1 0 0  0 0 1 1  0 0 0 1"/>
 </MultiTextureTransform></Appearance>
 <IndexedFaceSet coordIndex="0 1 2 -1">
   <Coordinate point="0 0 -.125 1 0 -1 0 0 -3"/>
   <TextureCoordinate4D DEF="Lots" mapping="assay" point=".5 .5 .125 1  1 1 2 2  2 2 12 4">
     <MetadataDouble containerField="metadata" name="tonnesPerLot" reference="urn:ore:sample" value=".5"/>
   </TextureCoordinate4D>
 </IndexedFaceSet></Shape></Scene></X3D>)",
                         sdk::Encoding::XML));
  auto lots = mine->scene().defs.at("Lots");
  auto spec = sdk::readField<x3d::core::SFNode>(*lots, "metadata").value();
  double tonnes =
      sdk::readField<x3d::core::MFDouble>(*spec, "value").value().at(0);
  auto id = mine->fullSnapshot().added.at(0);
  const auto &item = mine->extractor().item(id);
  const auto &ref = item.material.textures.at(0);
  auto table = ex::volumeOf(ref);
  if (!item.mesh || !table || ref.texCoordMapping != "assay")
    return 1;
  double accepted = 0, rejected = 0;
  for (auto i : item.mesh->indices) {
    auto raw = item.mesh->texcoords3.at(i);
    if (raw.z != -item.mesh->positions.at(i).z ||
        item.mesh->texcoordWeights.at(i) != (raw.z < 1    ? 1
                                             : raw.z == 1 ? 2
                                                          : 4))
      return 2;
    auto p = ex::applyTexture3DMatrix(ref, raw);
    auto pixel = ex::sampleVolume(*table, p.x, p.y, p.z, ref.repeatS,
                                  ref.repeatT, ref.repeatR, false);
    long grade = std::lround(pixel[0] * 255);
    // The sample exactly on the third bin's lower boundary qualifies.
    (grade >= 40 ? accepted : rejected) += tonnes * grade;
  }
  std::cout << "Silver in selected lots " << accepted << " g, below cutoff "
            << rejected << " g\n";
  return !(accepted == 60 && rejected == 5);
}
