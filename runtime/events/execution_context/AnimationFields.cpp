// The generated fields that take typed animation delivery (ADR-0114).
#include "execution_context/AnimationFields.hpp"

#include "x3d/nodes/ColorInterpolator.hpp"
#include "x3d/nodes/EaseInEaseOut.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/Material.hpp"
#include "x3d/nodes/OrientationInterpolator.hpp"
#include "x3d/nodes/PhysicalMaterial.hpp"
#include "x3d/nodes/PositionInterpolator.hpp"
#include "x3d/nodes/PositionInterpolator2D.hpp"
#include "x3d/nodes/ScalarInterpolator.hpp"
#include "x3d/nodes/SplinePositionInterpolator.hpp"
#include "x3d/nodes/SplinePositionInterpolator2D.hpp"
#include "x3d/nodes/SplineScalarInterpolator.hpp"
#include "x3d/nodes/SquadOrientationInterpolator.hpp"
#include "x3d/nodes/TextureTransform.hpp"
#include "x3d/nodes/TimeSensor.hpp"
#include "x3d/nodes/Transform.hpp"
#include "x3d/nodes/UnlitMaterial.hpp"

#include <typeinfo>
#include <variant>

namespace x3d::runtime {
namespace {
namespace xn = x3d::nodes;
using core::SFColor;
using core::SFFloat;
using core::SFRotation;
using core::SFVec2f;
using core::SFVec3f;
using Slot = FieldWriteEffects::Slot;

struct Entry {
  const std::type_info &type;
  std::string_view field;
  Slot slot;
  FieldWriteEffects::Write write = nullptr;
};

// The store a generated reflection setter makes, without the std::any. Material
// ranges are not checked here because the reflected setters do not either.
template <class Node, class Value, void (Node::*Set)(const Value &)>
Entry field(std::string_view name, Slot slot = Slot::Field) {
  return {typeid(Node), name, slot, [](void *node, const AnimationValue &value) {
    (static_cast<Node *>(node)->*Set)(std::get<Value>(value));
  }};
}

template <class Node>
Entry fraction() {
  // onSet_fraction can come from a virtual base, so it cannot be a template argument.
  return {typeid(Node), "set_fraction", Slot::Handler, [](void *node, const AnimationValue &value) {
    static_cast<Node *>(node)->onSet_fraction(std::get<SFFloat>(value));
  }};
}

template <class Node, class Value>
Entry output() {
  return field<Node, Value, &Node::emitValue_changed>("value_changed");
}
} // namespace

void prepareAnimationWrite(const X3DNode &node, std::string_view name, FieldWriteEffects &effects) {
  static const Entry entries[] = {
      {typeid(xn::TimeSensor), "elapsedTime", Slot::ElapsedTime},
      {typeid(xn::TimeSensor), "time", Slot::Time},
      {typeid(xn::TimeSensor), "fraction_changed", Slot::Fraction},
      {typeid(xn::PositionInterpolator), "set_fraction", Slot::PositionInput},
      {typeid(xn::PositionInterpolator), "value_changed", Slot::PositionOutput},
      {typeid(xn::OrientationInterpolator), "set_fraction", Slot::OrientationInput},
      {typeid(xn::OrientationInterpolator), "value_changed", Slot::OrientationOutput},
      {typeid(xn::Transform), "translation", Slot::Translation},
      {typeid(xn::Transform), "rotation", Slot::Rotation},

      fraction<xn::ScalarInterpolator>(), output<xn::ScalarInterpolator, SFFloat>(),
      fraction<xn::ColorInterpolator>(), output<xn::ColorInterpolator, SFColor>(),
      fraction<xn::PositionInterpolator2D>(), output<xn::PositionInterpolator2D, SFVec2f>(),
      fraction<xn::SplineScalarInterpolator>(), output<xn::SplineScalarInterpolator, SFFloat>(),
      fraction<xn::SplinePositionInterpolator>(), output<xn::SplinePositionInterpolator, SFVec3f>(),
      fraction<xn::SplinePositionInterpolator2D>(), output<xn::SplinePositionInterpolator2D, SFVec2f>(),
      fraction<xn::SquadOrientationInterpolator>(), output<xn::SquadOrientationInterpolator, SFRotation>(),
      fraction<xn::EaseInEaseOut>(),
      field<xn::EaseInEaseOut, SFFloat, &xn::EaseInEaseOut::emitModifiedFraction_changed>("modifiedFraction_changed"),

      field<xn::Transform, SFVec3f, &xn::Transform::setScale>("scale"),
      field<xn::Transform, SFVec3f, &xn::Transform::setCenter>("center"),
      field<xn::Transform, SFRotation, &xn::Transform::setScaleOrientation>("scaleOrientation"),
      field<xn::HAnimJoint, SFVec3f, &xn::HAnimJoint::setTranslation>("translation"),
      field<xn::HAnimJoint, SFRotation, &xn::HAnimJoint::setRotation>("rotation"),
      field<xn::HAnimJoint, SFVec3f, &xn::HAnimJoint::setScaleUnchecked>("scale"),
      field<xn::HAnimJoint, SFVec3f, &xn::HAnimJoint::setCenter>("center"),
      field<xn::HAnimJoint, SFRotation, &xn::HAnimJoint::setScaleOrientation>("scaleOrientation"),

      field<xn::Material, SFColor, &xn::Material::setDiffuseColorUnchecked>("diffuseColor"),
      field<xn::Material, SFColor, &xn::Material::setEmissiveColorUnchecked>("emissiveColor"),
      field<xn::Material, SFColor, &xn::Material::setSpecularColorUnchecked>("specularColor"),
      field<xn::Material, SFFloat, &xn::Material::setAmbientIntensityUnchecked>("ambientIntensity"),
      field<xn::Material, SFFloat, &xn::Material::setShininessUnchecked>("shininess"),
      field<xn::Material, SFFloat, &xn::Material::setTransparencyUnchecked>("transparency"),
      field<xn::PhysicalMaterial, SFColor, &xn::PhysicalMaterial::setBaseColorUnchecked>("baseColor"),
      field<xn::PhysicalMaterial, SFColor, &xn::PhysicalMaterial::setEmissiveColorUnchecked>("emissiveColor"),
      field<xn::PhysicalMaterial, SFFloat, &xn::PhysicalMaterial::setMetallicUnchecked>("metallic"),
      field<xn::PhysicalMaterial, SFFloat, &xn::PhysicalMaterial::setRoughnessUnchecked>("roughness"),
      field<xn::PhysicalMaterial, SFFloat, &xn::PhysicalMaterial::setTransparencyUnchecked>("transparency"),
      field<xn::UnlitMaterial, SFColor, &xn::UnlitMaterial::setEmissiveColorUnchecked>("emissiveColor"),
      field<xn::UnlitMaterial, SFFloat, &xn::UnlitMaterial::setTransparencyUnchecked>("transparency"),

      field<xn::TextureTransform, SFVec2f, &xn::TextureTransform::setTranslation>("translation"),
      field<xn::TextureTransform, SFVec2f, &xn::TextureTransform::setCenter>("center"),
      field<xn::TextureTransform, SFVec2f, &xn::TextureTransform::setScale>("scale"),
      field<xn::TextureTransform, SFFloat, &xn::TextureTransform::setRotation>("rotation"),
  };
  // Typed delivery marks the node dirty and nothing else, so a field that
  // also names nodes or feeds the pick meshes keeps the reflected path.
  if (effects.nodeField || effects.pickSource) return;
  for (const auto &entry : entries)
    if (entry.type == typeid(node) && entry.field == name) {
      effects.slot = entry.slot;
      effects.write = entry.write;
      effects.animationValue = true;
      return;
    }
}

} // namespace x3d::runtime
