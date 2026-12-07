#pragma once

#include "x3d/core/X3DReflection.hpp"
#include "x3d/core/X3Denums.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include <algorithm>
#include <any>
#include <functional>
#include <stdexcept>

#include "x3d/nodes/X3DNode.hpp"

#include "x3d/nodes/X3DChildNode.hpp"

#include "x3d/nodes/X3DBoundedObject.hpp"

namespace x3d::nodes {
using x3d::core::ColorSpaceChoices;
using x3d::core::FieldTable;
using x3d::core::MFFloat;
using x3d::core::MFQuaternion;
using x3d::core::MFVec3f;
using x3d::core::NodeVisitor;
using x3d::core::SFBool;
using x3d::core::X3DVersion;

/**
 * @class GaussianSplats
 * @brief The GaussianSplats node adds basic support for direct real-time
 * radiance field rendering of volume data without converting into surface or
 * line primitives.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/gaussianSplats.html#GaussianSplats
 */
class GaussianSplats : public virtual X3DChildNode,
                       public virtual X3DBoundedObject {
public:
  GaussianSplats() = default;

  ~GaussianSplats() = default;

  static SFBool getDefaultCastShadow() { return false; }

  static ColorSpaceChoices getDefaultColorSpace() {
    return ColorSpaceChoices::SRGB_REC709_DISPLAY;
  }

  static SFBool getDefaultPointerEvents() { return false; }

  static std::string getContainerFieldType() { return "xs:NMTOKEN"; }

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "GaussianSplats"; }

  static int componentLevel() { return 1; }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details castShadow defines whether this GaussianSplats node casts shadows
   * as produced by lighting nodes.
   */
  const SFBool &getCastShadow() const { return _castShadow; }

  /**
   * Access: inputOutput.
   * @details castShadow defines whether this GaussianSplats node casts shadows
   * as produced by lighting nodes.
   */
  void setCastShadow(const SFBool &value) { _castShadow = value; }

  /**
   * ColorSpaceChoices; access: inputOutput. Borrows the stored value.
   * @details The color space of the reconstructed color values, either
   * SRGB_REC709_DISPLAY or LIN_REC709_DISPLAY Hint: for details see
   * https://github.
   */
  const ColorSpaceChoices &getColorSpace() const { return _colorSpace; }

  /**
   * Access: inputOutput.
   * @details The color space of the reconstructed color values, either
   * SRGB_REC709_DISPLAY or LIN_REC709_DISPLAY Hint: for details see
   * https://github.
   */
  void setColorSpace(const ColorSpaceChoices &value) { _colorSpace = value; }

  /**
   * MFFloat; access: inputOutput. Borrows the stored value.
   * @details The opacities field defines the opacity of each individual
   * Gaussian splat.
   */
  const MFFloat &getOpacities() const { return _opacities; }

  /**
   * Access: inputOutput.
   * @details The opacities field defines the opacity of each individual
   * Gaussian splat.
   */
  void setOpacities(const MFFloat &value) { _opacities = value; }

  void setOpacities(MFFloat &&value) { _opacities = std::move(value); }

  /**
   * MFQuaternion; access: inputOutput. Borrows the stored value.
   * @details The orientations field values correspond to the orientation of
   * those axes in local space.
   */
  const MFQuaternion &getOrientations() const { return _orientations; }

  /**
   * Access: inputOutput.
   * @details The orientations field values correspond to the orientation of
   * those axes in local space.
   */
  void setOrientations(const MFQuaternion &value) { _orientations = value; }

  void setOrientations(MFQuaternion &&value) {

    _orientations = std::move(value);
  }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details indicates whether this GaussianSplats node is a target for pointer
   * events, if FALSE then it is ignored during pointer picking.
   */
  const SFBool &getPointerEvents() const { return _pointerEvents; }

  /**
   * Access: inputOutput.
   * @details indicates whether this GaussianSplats node is a target for pointer
   * events, if FALSE then it is ignored during pointer picking.
   */
  void setPointerEvents(const SFBool &value) { _pointerEvents = value; }

  /**
   * MFVec3f; access: inputOutput. Borrows the stored value.
   * @details The mean vector for the Gaussian splat is provided by the
   * positions of the mesh primitive.
   */
  const MFVec3f &getPositions() const { return _positions; }

  /**
   * Access: inputOutput.
   * @details The mean vector for the Gaussian splat is provided by the
   * positions of the mesh primitive.
   */
  void setPositions(const MFVec3f &value) { _positions = value; }

  void setPositions(MFVec3f &&value) { _positions = std::move(value); }

  /**
   * MFVec3f; access: inputOutput. Borrows the stored value.
   * @details The values in the scales field correspond to the spread of the
   * Gaussian along its local principal axes.
   */
  const MFVec3f &getScales() const { return _scales; }

  /**
   * Access: inputOutput.
   * @details The values in the scales field correspond to the spread of the
   * Gaussian along its local principal axes.
   */
  void setScales(const MFVec3f &value) { _scales = value; }

  void setScales(MFVec3f &&value) { _scales = std::move(value); }

  /**
   * MFVec3f; access: inputOutput. Borrows the stored value.
   * @details spherical harmonics data.
   */
  const MFVec3f &getSphericalHarmonicsDegree0Coef0() const {
    return _sphericalHarmonicsDegree0Coef0;
  }

  /**
   * Access: inputOutput.
   * @details spherical harmonics data.
   */
  void setSphericalHarmonicsDegree0Coef0(const MFVec3f &value) {

    _sphericalHarmonicsDegree0Coef0 = value;
  }

  void setSphericalHarmonicsDegree0Coef0(MFVec3f &&value) {

    _sphericalHarmonicsDegree0Coef0 = std::move(value);
  }

  /**
   * MFVec3f; access: inputOutput. Borrows the stored value.
   * @details spherical harmonics data.
   */
  const MFVec3f &getSphericalHarmonicsDegree1Coef0() const {
    return _sphericalHarmonicsDegree1Coef0;
  }

  /**
   * Access: inputOutput.
   * @details spherical harmonics data.
   */
  void setSphericalHarmonicsDegree1Coef0(const MFVec3f &value) {

    _sphericalHarmonicsDegree1Coef0 = value;
  }

  void setSphericalHarmonicsDegree1Coef0(MFVec3f &&value) {

    _sphericalHarmonicsDegree1Coef0 = std::move(value);
  }

  /**
   * MFVec3f; access: inputOutput. Borrows the stored value.
   * @details spherical harmonics data.
   */
  const MFVec3f &getSphericalHarmonicsDegree1Coef1() const {
    return _sphericalHarmonicsDegree1Coef1;
  }

  /**
   * Access: inputOutput.
   * @details spherical harmonics data.
   */
  void setSphericalHarmonicsDegree1Coef1(const MFVec3f &value) {

    _sphericalHarmonicsDegree1Coef1 = value;
  }

  void setSphericalHarmonicsDegree1Coef1(MFVec3f &&value) {

    _sphericalHarmonicsDegree1Coef1 = std::move(value);
  }

  /**
   * MFVec3f; access: inputOutput. Borrows the stored value.
   * @details spherical harmonics data.
   */
  const MFVec3f &getSphericalHarmonicsDegree1Coef2() const {
    return _sphericalHarmonicsDegree1Coef2;
  }

  /**
   * Access: inputOutput.
   * @details spherical harmonics data.
   */
  void setSphericalHarmonicsDegree1Coef2(const MFVec3f &value) {

    _sphericalHarmonicsDegree1Coef2 = value;
  }

  void setSphericalHarmonicsDegree1Coef2(MFVec3f &&value) {

    _sphericalHarmonicsDegree1Coef2 = std::move(value);
  }

  /**
   * MFVec3f; access: inputOutput. Borrows the stored value.
   * @details spherical harmonics data.
   */
  const MFVec3f &getSphericalHarmonicsDegree2Coef0() const {
    return _sphericalHarmonicsDegree2Coef0;
  }

  /**
   * Access: inputOutput.
   * @details spherical harmonics data.
   */
  void setSphericalHarmonicsDegree2Coef0(const MFVec3f &value) {

    _sphericalHarmonicsDegree2Coef0 = value;
  }

  void setSphericalHarmonicsDegree2Coef0(MFVec3f &&value) {

    _sphericalHarmonicsDegree2Coef0 = std::move(value);
  }

  /**
   * MFVec3f; access: inputOutput. Borrows the stored value.
   * @details spherical harmonics data.
   */
  const MFVec3f &getSphericalHarmonicsDegree2Coef1() const {
    return _sphericalHarmonicsDegree2Coef1;
  }

  /**
   * Access: inputOutput.
   * @details spherical harmonics data.
   */
  void setSphericalHarmonicsDegree2Coef1(const MFVec3f &value) {

    _sphericalHarmonicsDegree2Coef1 = value;
  }

  void setSphericalHarmonicsDegree2Coef1(MFVec3f &&value) {

    _sphericalHarmonicsDegree2Coef1 = std::move(value);
  }

  /**
   * MFVec3f; access: inputOutput. Borrows the stored value.
   * @details spherical harmonics data.
   */
  const MFVec3f &getSphericalHarmonicsDegree2Coef2() const {
    return _sphericalHarmonicsDegree2Coef2;
  }

  /**
   * Access: inputOutput.
   * @details spherical harmonics data.
   */
  void setSphericalHarmonicsDegree2Coef2(const MFVec3f &value) {

    _sphericalHarmonicsDegree2Coef2 = value;
  }

  void setSphericalHarmonicsDegree2Coef2(MFVec3f &&value) {

    _sphericalHarmonicsDegree2Coef2 = std::move(value);
  }

  /**
   * MFVec3f; access: inputOutput. Borrows the stored value.
   * @details spherical harmonics data.
   */
  const MFVec3f &getSphericalHarmonicsDegree2Coef3() const {
    return _sphericalHarmonicsDegree2Coef3;
  }

  /**
   * Access: inputOutput.
   * @details spherical harmonics data.
   */
  void setSphericalHarmonicsDegree2Coef3(const MFVec3f &value) {

    _sphericalHarmonicsDegree2Coef3 = value;
  }

  void setSphericalHarmonicsDegree2Coef3(MFVec3f &&value) {

    _sphericalHarmonicsDegree2Coef3 = std::move(value);
  }

  /**
   * MFVec3f; access: inputOutput. Borrows the stored value.
   * @details spherical harmonics data.
   */
  const MFVec3f &getSphericalHarmonicsDegree2Coef4() const {
    return _sphericalHarmonicsDegree2Coef4;
  }

  /**
   * Access: inputOutput.
   * @details spherical harmonics data.
   */
  void setSphericalHarmonicsDegree2Coef4(const MFVec3f &value) {

    _sphericalHarmonicsDegree2Coef4 = value;
  }

  void setSphericalHarmonicsDegree2Coef4(MFVec3f &&value) {

    _sphericalHarmonicsDegree2Coef4 = std::move(value);
  }

  /**
   * MFVec3f; access: inputOutput. Borrows the stored value.
   * @details spherical harmonics data.
   */
  const MFVec3f &getSphericalHarmonicsDegree3Coef0() const {
    return _sphericalHarmonicsDegree3Coef0;
  }

  /**
   * Access: inputOutput.
   * @details spherical harmonics data.
   */
  void setSphericalHarmonicsDegree3Coef0(const MFVec3f &value) {

    _sphericalHarmonicsDegree3Coef0 = value;
  }

  void setSphericalHarmonicsDegree3Coef0(MFVec3f &&value) {

    _sphericalHarmonicsDegree3Coef0 = std::move(value);
  }

  /**
   * MFVec3f; access: inputOutput. Borrows the stored value.
   * @details spherical harmonics data.
   */
  const MFVec3f &getSphericalHarmonicsDegree3Coef1() const {
    return _sphericalHarmonicsDegree3Coef1;
  }

  /**
   * Access: inputOutput.
   * @details spherical harmonics data.
   */
  void setSphericalHarmonicsDegree3Coef1(const MFVec3f &value) {

    _sphericalHarmonicsDegree3Coef1 = value;
  }

  void setSphericalHarmonicsDegree3Coef1(MFVec3f &&value) {

    _sphericalHarmonicsDegree3Coef1 = std::move(value);
  }

  /**
   * MFVec3f; access: inputOutput. Borrows the stored value.
   * @details spherical harmonics data.
   */
  const MFVec3f &getSphericalHarmonicsDegree3Coef2() const {
    return _sphericalHarmonicsDegree3Coef2;
  }

  /**
   * Access: inputOutput.
   * @details spherical harmonics data.
   */
  void setSphericalHarmonicsDegree3Coef2(const MFVec3f &value) {

    _sphericalHarmonicsDegree3Coef2 = value;
  }

  void setSphericalHarmonicsDegree3Coef2(MFVec3f &&value) {

    _sphericalHarmonicsDegree3Coef2 = std::move(value);
  }

  /**
   * MFVec3f; access: inputOutput. Borrows the stored value.
   * @details spherical harmonics data.
   */
  const MFVec3f &getSphericalHarmonicsDegree3Coef3() const {
    return _sphericalHarmonicsDegree3Coef3;
  }

  /**
   * Access: inputOutput.
   * @details spherical harmonics data.
   */
  void setSphericalHarmonicsDegree3Coef3(const MFVec3f &value) {

    _sphericalHarmonicsDegree3Coef3 = value;
  }

  void setSphericalHarmonicsDegree3Coef3(MFVec3f &&value) {

    _sphericalHarmonicsDegree3Coef3 = std::move(value);
  }

  /**
   * MFVec3f; access: inputOutput. Borrows the stored value.
   * @details spherical harmonics data.
   */
  const MFVec3f &getSphericalHarmonicsDegree3Coef4() const {
    return _sphericalHarmonicsDegree3Coef4;
  }

  /**
   * Access: inputOutput.
   * @details spherical harmonics data.
   */
  void setSphericalHarmonicsDegree3Coef4(const MFVec3f &value) {

    _sphericalHarmonicsDegree3Coef4 = value;
  }

  void setSphericalHarmonicsDegree3Coef4(MFVec3f &&value) {

    _sphericalHarmonicsDegree3Coef4 = std::move(value);
  }

  /**
   * MFVec3f; access: inputOutput. Borrows the stored value.
   * @details spherical harmonics data.
   */
  const MFVec3f &getSphericalHarmonicsDegree3Coef5() const {
    return _sphericalHarmonicsDegree3Coef5;
  }

  /**
   * Access: inputOutput.
   * @details spherical harmonics data.
   */
  void setSphericalHarmonicsDegree3Coef5(const MFVec3f &value) {

    _sphericalHarmonicsDegree3Coef5 = value;
  }

  void setSphericalHarmonicsDegree3Coef5(MFVec3f &&value) {

    _sphericalHarmonicsDegree3Coef5 = std::move(value);
  }

  /**
   * MFVec3f; access: inputOutput. Borrows the stored value.
   * @details spherical harmonics data.
   */
  const MFVec3f &getSphericalHarmonicsDegree3Coef6() const {
    return _sphericalHarmonicsDegree3Coef6;
  }

  /**
   * Access: inputOutput.
   * @details spherical harmonics data.
   */
  void setSphericalHarmonicsDegree3Coef6(const MFVec3f &value) {

    _sphericalHarmonicsDegree3Coef6 = value;
  }

  void setSphericalHarmonicsDegree3Coef6(MFVec3f &&value) {

    _sphericalHarmonicsDegree3Coef6 = std::move(value);
  }

  std::string nodeTypeName() const override;

  /**
   * Parent field used when an X3D-XML element omits containerField.
   */
  std::string defaultContainerField() const override;

  /**
   * Earliest X3D version that defines this node type (ADR-0077).
   */
  X3DVersion introducedIn() const override;

  /**
   * Own and inherited fields; the table lives for the lifetime of the program.
   */
  const FieldTable &fields() const override;

  void accept(NodeVisitor &visitor) const override;

private:
  SFBool _castShadow{false};

  ColorSpaceChoices _colorSpace{ColorSpaceChoices::SRGB_REC709_DISPLAY};

  MFFloat _opacities{};

  MFQuaternion _orientations{};

  SFBool _pointerEvents{false};

  MFVec3f _positions{};

  MFVec3f _scales{};

  MFVec3f _sphericalHarmonicsDegree0Coef0{};

  MFVec3f _sphericalHarmonicsDegree1Coef0{};

  MFVec3f _sphericalHarmonicsDegree1Coef1{};

  MFVec3f _sphericalHarmonicsDegree1Coef2{};

  MFVec3f _sphericalHarmonicsDegree2Coef0{};

  MFVec3f _sphericalHarmonicsDegree2Coef1{};

  MFVec3f _sphericalHarmonicsDegree2Coef2{};

  MFVec3f _sphericalHarmonicsDegree2Coef3{};

  MFVec3f _sphericalHarmonicsDegree2Coef4{};

  MFVec3f _sphericalHarmonicsDegree3Coef0{};

  MFVec3f _sphericalHarmonicsDegree3Coef1{};

  MFVec3f _sphericalHarmonicsDegree3Coef2{};

  MFVec3f _sphericalHarmonicsDegree3Coef3{};

  MFVec3f _sphericalHarmonicsDegree3Coef4{};

  MFVec3f _sphericalHarmonicsDegree3Coef5{};

  MFVec3f _sphericalHarmonicsDegree3Coef6{};
};

} // namespace x3d::nodes
