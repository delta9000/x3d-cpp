#include "x3d/nodes/GaussianSplats.hpp"

namespace x3d::nodes {
using namespace x3d::core;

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
          return std::any(dynamic_cast<const GaussianSplats &>(n)
                              .X3DBoundedObject::getBboxCenter());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n)
              .X3DBoundedObject::setBboxCenterUnchecked(
                  std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n)
                       .X3DBoundedObject::getBboxCenter(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "bboxDisplay", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const GaussianSplats &>(n)
                              .X3DBoundedObject::getBboxDisplay());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).X3DBoundedObject::setBboxDisplay(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n)
                       .X3DBoundedObject::getBboxDisplay(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "bboxSize", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const GaussianSplats &>(n)
                              .X3DBoundedObject::getBboxSize());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n)
              .X3DBoundedObject::setBboxSizeUnchecked(
                  std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n)
                       .X3DBoundedObject::getBboxSize(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "castShadow", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const GaussianSplats &>(n).getCastShadow());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).setCastShadow(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n).getCastShadow(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "colorSpace", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const GaussianSplats &>(n).getColorSpace());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).setColorSpace(
              std::any_cast<ColorSpaceChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(
              dynamic_cast<const GaussianSplats &>(n).getColorSpace());
        },

        [](X3DNode &n, const std::string &s) {
          ColorSpaceChoices ev;
          if (from_string(s, ev))
            dynamic_cast<GaussianSplats &>(n).setColorSpace(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n).getColorSpace(),
                  &typeid(ColorSpaceChoices)};
        },

        X3DVersion{4, 1}

        ,
        std::span<const char *const>(EnumTokens<ColorSpaceChoices>::values)

    });

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const GaussianSplats &>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const GaussianSplats &>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &dynamic_cast<const GaussianSplats &>(n).X3DNode::getMetadata(),
              &typeid(SFNode)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "opacities", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const GaussianSplats &>(n).getOpacities());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).setOpacities(
              std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n).getOpacities(),
                  &typeid(MFFloat)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "orientations", X3DFieldType::MFQuaternion, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const GaussianSplats &>(n).getOrientations());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).setOrientations(
              std::any_cast<MFQuaternion>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n).getOrientations(),
                  &typeid(MFQuaternion)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "pointerEvents", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const GaussianSplats &>(n).getPointerEvents());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).setPointerEvents(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n).getPointerEvents(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "positions", X3DFieldType::MFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const GaussianSplats &>(n).getPositions());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).setPositions(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n).getPositions(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "scales", X3DFieldType::MFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const GaussianSplats &>(n).getScales());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).setScales(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n).getScales(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree0Coef0", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const GaussianSplats &>(n)
                              .getSphericalHarmonicsDegree0Coef0());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).setSphericalHarmonicsDegree0Coef0(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n)
                       .getSphericalHarmonicsDegree0Coef0(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree1Coef0", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const GaussianSplats &>(n)
                              .getSphericalHarmonicsDegree1Coef0());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).setSphericalHarmonicsDegree1Coef0(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n)
                       .getSphericalHarmonicsDegree1Coef0(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree1Coef1", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const GaussianSplats &>(n)
                              .getSphericalHarmonicsDegree1Coef1());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).setSphericalHarmonicsDegree1Coef1(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n)
                       .getSphericalHarmonicsDegree1Coef1(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree1Coef2", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const GaussianSplats &>(n)
                              .getSphericalHarmonicsDegree1Coef2());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).setSphericalHarmonicsDegree1Coef2(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n)
                       .getSphericalHarmonicsDegree1Coef2(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree2Coef0", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const GaussianSplats &>(n)
                              .getSphericalHarmonicsDegree2Coef0());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).setSphericalHarmonicsDegree2Coef0(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n)
                       .getSphericalHarmonicsDegree2Coef0(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree2Coef1", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const GaussianSplats &>(n)
                              .getSphericalHarmonicsDegree2Coef1());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).setSphericalHarmonicsDegree2Coef1(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n)
                       .getSphericalHarmonicsDegree2Coef1(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree2Coef2", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const GaussianSplats &>(n)
                              .getSphericalHarmonicsDegree2Coef2());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).setSphericalHarmonicsDegree2Coef2(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n)
                       .getSphericalHarmonicsDegree2Coef2(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree2Coef3", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const GaussianSplats &>(n)
                              .getSphericalHarmonicsDegree2Coef3());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).setSphericalHarmonicsDegree2Coef3(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n)
                       .getSphericalHarmonicsDegree2Coef3(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree2Coef4", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const GaussianSplats &>(n)
                              .getSphericalHarmonicsDegree2Coef4());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).setSphericalHarmonicsDegree2Coef4(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n)
                       .getSphericalHarmonicsDegree2Coef4(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree3Coef0", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const GaussianSplats &>(n)
                              .getSphericalHarmonicsDegree3Coef0());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).setSphericalHarmonicsDegree3Coef0(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n)
                       .getSphericalHarmonicsDegree3Coef0(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree3Coef1", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const GaussianSplats &>(n)
                              .getSphericalHarmonicsDegree3Coef1());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).setSphericalHarmonicsDegree3Coef1(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n)
                       .getSphericalHarmonicsDegree3Coef1(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree3Coef2", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const GaussianSplats &>(n)
                              .getSphericalHarmonicsDegree3Coef2());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).setSphericalHarmonicsDegree3Coef2(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n)
                       .getSphericalHarmonicsDegree3Coef2(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree3Coef3", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const GaussianSplats &>(n)
                              .getSphericalHarmonicsDegree3Coef3());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).setSphericalHarmonicsDegree3Coef3(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n)
                       .getSphericalHarmonicsDegree3Coef3(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree3Coef4", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const GaussianSplats &>(n)
                              .getSphericalHarmonicsDegree3Coef4());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).setSphericalHarmonicsDegree3Coef4(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n)
                       .getSphericalHarmonicsDegree3Coef4(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree3Coef5", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const GaussianSplats &>(n)
                              .getSphericalHarmonicsDegree3Coef5());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).setSphericalHarmonicsDegree3Coef5(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n)
                       .getSphericalHarmonicsDegree3Coef5(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "sphericalHarmonicsDegree3Coef6", X3DFieldType::MFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const GaussianSplats &>(n)
                              .getSphericalHarmonicsDegree3Coef6());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).setSphericalHarmonicsDegree3Coef6(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n)
                       .getSphericalHarmonicsDegree3Coef6(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "visible", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const GaussianSplats &>(n)
                              .X3DBoundedObject::getVisible());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).X3DBoundedObject::setVisible(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n)
                       .X3DBoundedObject::getVisible(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const GaussianSplats &>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const GaussianSplats &>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const GaussianSplats &>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const GaussianSplats &>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const GaussianSplats &>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<GaussianSplats &>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const GaussianSplats &>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 1}

    });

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
} // namespace factory_detail

} // namespace x3d::nodes
