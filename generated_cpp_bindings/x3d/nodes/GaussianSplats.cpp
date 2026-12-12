#include "x3d/nodes/GaussianSplats.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

GaussianSplats::GaussianSplats() noexcept
    : _castShadow{getDefaultCastShadow()}, _opacities{}, _orientations{},
      _pointerEvents{getDefaultPointerEvents()}, _positions{}, _scales{},
      _sphericalHarmonicsDegree0Coef0{}, _sphericalHarmonicsDegree1Coef0{},
      _sphericalHarmonicsDegree1Coef1{}, _sphericalHarmonicsDegree1Coef2{},
      _sphericalHarmonicsDegree2Coef0{}, _sphericalHarmonicsDegree2Coef1{},
      _sphericalHarmonicsDegree2Coef2{}, _sphericalHarmonicsDegree2Coef3{},
      _sphericalHarmonicsDegree2Coef4{}, _sphericalHarmonicsDegree3Coef0{},
      _sphericalHarmonicsDegree3Coef1{}, _sphericalHarmonicsDegree3Coef2{},
      _sphericalHarmonicsDegree3Coef3{}, _sphericalHarmonicsDegree3Coef4{},
      _sphericalHarmonicsDegree3Coef5{}, _sphericalHarmonicsDegree3Coef6{} {}

GaussianSplats::~GaussianSplats() = default;

std::string GaussianSplats::getContainerFieldType() { return "xs:NMTOKEN"; }

SFBool GaussianSplats::getDefaultCastShadow() { return false; }

ColorSpaceChoices GaussianSplats::getDefaultColorSpace() {
  return ColorSpaceChoices::SRGB_REC709_DISPLAY;
}

void GaussianSplats::setOpacities(const MFFloat &value) { _opacities = value; }

void GaussianSplats::setOpacities(MFFloat &&value) {
  _opacities = std::move(value);
}

void GaussianSplats::setOrientations(const MFQuaternion &value) {
  _orientations = value;
}

void GaussianSplats::setOrientations(MFQuaternion &&value) {
  _orientations = std::move(value);
}

SFBool GaussianSplats::getDefaultPointerEvents() { return false; }

void GaussianSplats::setPositions(const MFVec3f &value) { _positions = value; }

void GaussianSplats::setPositions(MFVec3f &&value) {
  _positions = std::move(value);
}

void GaussianSplats::setScales(const MFVec3f &value) { _scales = value; }

void GaussianSplats::setScales(MFVec3f &&value) { _scales = std::move(value); }

void GaussianSplats::setSphericalHarmonicsDegree0Coef0(const MFVec3f &value) {
  _sphericalHarmonicsDegree0Coef0 = value;
}

void GaussianSplats::setSphericalHarmonicsDegree0Coef0(MFVec3f &&value) {
  _sphericalHarmonicsDegree0Coef0 = std::move(value);
}

void GaussianSplats::setSphericalHarmonicsDegree1Coef0(const MFVec3f &value) {
  _sphericalHarmonicsDegree1Coef0 = value;
}

void GaussianSplats::setSphericalHarmonicsDegree1Coef0(MFVec3f &&value) {
  _sphericalHarmonicsDegree1Coef0 = std::move(value);
}

void GaussianSplats::setSphericalHarmonicsDegree1Coef1(const MFVec3f &value) {
  _sphericalHarmonicsDegree1Coef1 = value;
}

void GaussianSplats::setSphericalHarmonicsDegree1Coef1(MFVec3f &&value) {
  _sphericalHarmonicsDegree1Coef1 = std::move(value);
}

void GaussianSplats::setSphericalHarmonicsDegree1Coef2(const MFVec3f &value) {
  _sphericalHarmonicsDegree1Coef2 = value;
}

void GaussianSplats::setSphericalHarmonicsDegree1Coef2(MFVec3f &&value) {
  _sphericalHarmonicsDegree1Coef2 = std::move(value);
}

void GaussianSplats::setSphericalHarmonicsDegree2Coef0(const MFVec3f &value) {
  _sphericalHarmonicsDegree2Coef0 = value;
}

void GaussianSplats::setSphericalHarmonicsDegree2Coef0(MFVec3f &&value) {
  _sphericalHarmonicsDegree2Coef0 = std::move(value);
}

void GaussianSplats::setSphericalHarmonicsDegree2Coef1(const MFVec3f &value) {
  _sphericalHarmonicsDegree2Coef1 = value;
}

void GaussianSplats::setSphericalHarmonicsDegree2Coef1(MFVec3f &&value) {
  _sphericalHarmonicsDegree2Coef1 = std::move(value);
}

void GaussianSplats::setSphericalHarmonicsDegree2Coef2(const MFVec3f &value) {
  _sphericalHarmonicsDegree2Coef2 = value;
}

void GaussianSplats::setSphericalHarmonicsDegree2Coef2(MFVec3f &&value) {
  _sphericalHarmonicsDegree2Coef2 = std::move(value);
}

void GaussianSplats::setSphericalHarmonicsDegree2Coef3(const MFVec3f &value) {
  _sphericalHarmonicsDegree2Coef3 = value;
}

void GaussianSplats::setSphericalHarmonicsDegree2Coef3(MFVec3f &&value) {
  _sphericalHarmonicsDegree2Coef3 = std::move(value);
}

void GaussianSplats::setSphericalHarmonicsDegree2Coef4(const MFVec3f &value) {
  _sphericalHarmonicsDegree2Coef4 = value;
}

void GaussianSplats::setSphericalHarmonicsDegree2Coef4(MFVec3f &&value) {
  _sphericalHarmonicsDegree2Coef4 = std::move(value);
}

void GaussianSplats::setSphericalHarmonicsDegree3Coef0(const MFVec3f &value) {
  _sphericalHarmonicsDegree3Coef0 = value;
}

void GaussianSplats::setSphericalHarmonicsDegree3Coef0(MFVec3f &&value) {
  _sphericalHarmonicsDegree3Coef0 = std::move(value);
}

void GaussianSplats::setSphericalHarmonicsDegree3Coef1(const MFVec3f &value) {
  _sphericalHarmonicsDegree3Coef1 = value;
}

void GaussianSplats::setSphericalHarmonicsDegree3Coef1(MFVec3f &&value) {
  _sphericalHarmonicsDegree3Coef1 = std::move(value);
}

void GaussianSplats::setSphericalHarmonicsDegree3Coef2(const MFVec3f &value) {
  _sphericalHarmonicsDegree3Coef2 = value;
}

void GaussianSplats::setSphericalHarmonicsDegree3Coef2(MFVec3f &&value) {
  _sphericalHarmonicsDegree3Coef2 = std::move(value);
}

void GaussianSplats::setSphericalHarmonicsDegree3Coef3(const MFVec3f &value) {
  _sphericalHarmonicsDegree3Coef3 = value;
}

void GaussianSplats::setSphericalHarmonicsDegree3Coef3(MFVec3f &&value) {
  _sphericalHarmonicsDegree3Coef3 = std::move(value);
}

void GaussianSplats::setSphericalHarmonicsDegree3Coef4(const MFVec3f &value) {
  _sphericalHarmonicsDegree3Coef4 = value;
}

void GaussianSplats::setSphericalHarmonicsDegree3Coef4(MFVec3f &&value) {
  _sphericalHarmonicsDegree3Coef4 = std::move(value);
}

void GaussianSplats::setSphericalHarmonicsDegree3Coef5(const MFVec3f &value) {
  _sphericalHarmonicsDegree3Coef5 = value;
}

void GaussianSplats::setSphericalHarmonicsDegree3Coef5(MFVec3f &&value) {
  _sphericalHarmonicsDegree3Coef5 = std::move(value);
}

void GaussianSplats::setSphericalHarmonicsDegree3Coef6(const MFVec3f &value) {
  _sphericalHarmonicsDegree3Coef6 = value;
}

void GaussianSplats::setSphericalHarmonicsDegree3Coef6(MFVec3f &&value) {
  _sphericalHarmonicsDegree3Coef6 = std::move(value);
}

std::string GaussianSplats::nodeTypeName() const { return "GaussianSplats"; }

std::string GaussianSplats::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion GaussianSplats::introducedIn() const { return X3DVersion{4, 1}; }

const FieldTable &GaussianSplats::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "bboxCenter", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GaussianSplats>(n)
                              .X3DBoundedObject::getBboxCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).X3DBoundedObject::setBboxCenterUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n)
                       .X3DBoundedObject::getBboxCenter(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "bboxDisplay", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GaussianSplats>(n)
                              .X3DBoundedObject::getBboxDisplay());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).X3DBoundedObject::setBboxDisplay(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n)
                       .X3DBoundedObject::getBboxDisplay(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "bboxSize", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GaussianSplats>(n)
                              .X3DBoundedObject::getBboxSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).X3DBoundedObject::setBboxSizeUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n)
                       .X3DBoundedObject::getBboxSize(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "castShadow", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GaussianSplats>(n).getCastShadow());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).setCastShadow(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n).getCastShadow(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "colorSpace", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GaussianSplats>(n).getColorSpace());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).setColorSpace(
              std::any_cast<ColorSpaceChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(nodeCast<const GaussianSplats>(n).getColorSpace());
        },

        [](X3DNode &n, const std::string &s) {
          ColorSpaceChoices ev;
          if (from_string(s, ev))
            nodeCast<GaussianSplats>(n).setColorSpace(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n).getColorSpace(),
                  &typeid(ColorSpaceChoices)};
        },

        X3DVersion{4, 1},
        std::span<const char *const>(EnumTokens<ColorSpaceChoices>::values)});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GaussianSplats>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GaussianSplats>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "opacities", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GaussianSplats>(n).getOpacities());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).setOpacities(std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n).getOpacities(),
                  &typeid(MFFloat)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "orientations", X3DFieldType::MFQuaternion, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GaussianSplats>(n).getOrientations());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).setOrientations(
              std::any_cast<MFQuaternion>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n).getOrientations(),
                  &typeid(MFQuaternion)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "pointerEvents", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GaussianSplats>(n).getPointerEvents());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).setPointerEvents(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n).getPointerEvents(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "positions", X3DFieldType::MFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GaussianSplats>(n).getPositions());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).setPositions(std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n).getPositions(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "scales", X3DFieldType::MFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GaussianSplats>(n).getScales());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).setScales(std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n).getScales(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree0Coef0", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GaussianSplats>(n)
                              .getSphericalHarmonicsDegree0Coef0());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).setSphericalHarmonicsDegree0Coef0(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n)
                       .getSphericalHarmonicsDegree0Coef0(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree1Coef0", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GaussianSplats>(n)
                              .getSphericalHarmonicsDegree1Coef0());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).setSphericalHarmonicsDegree1Coef0(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n)
                       .getSphericalHarmonicsDegree1Coef0(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree1Coef1", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GaussianSplats>(n)
                              .getSphericalHarmonicsDegree1Coef1());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).setSphericalHarmonicsDegree1Coef1(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n)
                       .getSphericalHarmonicsDegree1Coef1(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree1Coef2", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GaussianSplats>(n)
                              .getSphericalHarmonicsDegree1Coef2());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).setSphericalHarmonicsDegree1Coef2(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n)
                       .getSphericalHarmonicsDegree1Coef2(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree2Coef0", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GaussianSplats>(n)
                              .getSphericalHarmonicsDegree2Coef0());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).setSphericalHarmonicsDegree2Coef0(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n)
                       .getSphericalHarmonicsDegree2Coef0(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree2Coef1", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GaussianSplats>(n)
                              .getSphericalHarmonicsDegree2Coef1());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).setSphericalHarmonicsDegree2Coef1(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n)
                       .getSphericalHarmonicsDegree2Coef1(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree2Coef2", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GaussianSplats>(n)
                              .getSphericalHarmonicsDegree2Coef2());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).setSphericalHarmonicsDegree2Coef2(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n)
                       .getSphericalHarmonicsDegree2Coef2(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree2Coef3", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GaussianSplats>(n)
                              .getSphericalHarmonicsDegree2Coef3());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).setSphericalHarmonicsDegree2Coef3(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n)
                       .getSphericalHarmonicsDegree2Coef3(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree2Coef4", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GaussianSplats>(n)
                              .getSphericalHarmonicsDegree2Coef4());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).setSphericalHarmonicsDegree2Coef4(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n)
                       .getSphericalHarmonicsDegree2Coef4(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree3Coef0", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GaussianSplats>(n)
                              .getSphericalHarmonicsDegree3Coef0());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).setSphericalHarmonicsDegree3Coef0(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n)
                       .getSphericalHarmonicsDegree3Coef0(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree3Coef1", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GaussianSplats>(n)
                              .getSphericalHarmonicsDegree3Coef1());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).setSphericalHarmonicsDegree3Coef1(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n)
                       .getSphericalHarmonicsDegree3Coef1(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree3Coef2", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GaussianSplats>(n)
                              .getSphericalHarmonicsDegree3Coef2());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).setSphericalHarmonicsDegree3Coef2(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n)
                       .getSphericalHarmonicsDegree3Coef2(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree3Coef3", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GaussianSplats>(n)
                              .getSphericalHarmonicsDegree3Coef3());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).setSphericalHarmonicsDegree3Coef3(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n)
                       .getSphericalHarmonicsDegree3Coef3(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree3Coef4", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GaussianSplats>(n)
                              .getSphericalHarmonicsDegree3Coef4());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).setSphericalHarmonicsDegree3Coef4(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n)
                       .getSphericalHarmonicsDegree3Coef4(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree3Coef5", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GaussianSplats>(n)
                              .getSphericalHarmonicsDegree3Coef5());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).setSphericalHarmonicsDegree3Coef5(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n)
                       .getSphericalHarmonicsDegree3Coef5(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree3Coef6", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GaussianSplats>(n)
                              .getSphericalHarmonicsDegree3Coef6());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).setSphericalHarmonicsDegree3Coef6(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n)
                       .getSphericalHarmonicsDegree3Coef6(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "visible", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GaussianSplats>(n).X3DBoundedObject::getVisible());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).X3DBoundedObject::setVisible(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const GaussianSplats>(n).X3DBoundedObject::getVisible(),
              &typeid(SFBool)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GaussianSplats>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GaussianSplats>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GaussianSplats>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GaussianSplats>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GaussianSplats>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GaussianSplats>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GaussianSplats>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 1}});

    return t;
  }();
  return table;
}

void GaussianSplats::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createGaussianSplats() {
  return std::make_shared<GaussianSplats>();
}

static void cloneFields(const GaussianSplats &src, GaussianSplats &dst,
                        Remap &remap) {
  dst.X3DBoundedObject::setBboxCenterUnchecked(
      src.X3DBoundedObject::getBboxCenter());
  dst.X3DBoundedObject::setBboxDisplay(src.X3DBoundedObject::getBboxDisplay());
  dst.X3DBoundedObject::setBboxSizeUnchecked(
      src.X3DBoundedObject::getBboxSize());
  dst.setCastShadow(src.getCastShadow());
  dst.setColorSpace(src.getColorSpace());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setOpacities(src.getOpacities());
  dst.setOrientations(src.getOrientations());
  dst.setPointerEvents(src.getPointerEvents());
  dst.setPositions(src.getPositions());
  dst.setScales(src.getScales());
  dst.setSphericalHarmonicsDegree0Coef0(
      src.getSphericalHarmonicsDegree0Coef0());
  dst.setSphericalHarmonicsDegree1Coef0(
      src.getSphericalHarmonicsDegree1Coef0());
  dst.setSphericalHarmonicsDegree1Coef1(
      src.getSphericalHarmonicsDegree1Coef1());
  dst.setSphericalHarmonicsDegree1Coef2(
      src.getSphericalHarmonicsDegree1Coef2());
  dst.setSphericalHarmonicsDegree2Coef0(
      src.getSphericalHarmonicsDegree2Coef0());
  dst.setSphericalHarmonicsDegree2Coef1(
      src.getSphericalHarmonicsDegree2Coef1());
  dst.setSphericalHarmonicsDegree2Coef2(
      src.getSphericalHarmonicsDegree2Coef2());
  dst.setSphericalHarmonicsDegree2Coef3(
      src.getSphericalHarmonicsDegree2Coef3());
  dst.setSphericalHarmonicsDegree2Coef4(
      src.getSphericalHarmonicsDegree2Coef4());
  dst.setSphericalHarmonicsDegree3Coef0(
      src.getSphericalHarmonicsDegree3Coef0());
  dst.setSphericalHarmonicsDegree3Coef1(
      src.getSphericalHarmonicsDegree3Coef1());
  dst.setSphericalHarmonicsDegree3Coef2(
      src.getSphericalHarmonicsDegree3Coef2());
  dst.setSphericalHarmonicsDegree3Coef3(
      src.getSphericalHarmonicsDegree3Coef3());
  dst.setSphericalHarmonicsDegree3Coef4(
      src.getSphericalHarmonicsDegree3Coef4());
  dst.setSphericalHarmonicsDegree3Coef5(
      src.getSphericalHarmonicsDegree3Coef5());
  dst.setSphericalHarmonicsDegree3Coef6(
      src.getSphericalHarmonicsDegree3Coef6());
  dst.X3DBoundedObject::setVisible(src.X3DBoundedObject::getVisible());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneGaussianSplats(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(GaussianSplats))
    return nullptr;
  auto dst = std::make_shared<GaussianSplats>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const GaussianSplats>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
