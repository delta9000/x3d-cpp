#include "x3d/nodes/ParticleSystem.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

ParticleSystem::ParticleSystem()
    : _color{getDefaultColor()}, _colorKey{},
      _createParticles{getDefaultCreateParticles()},
      _emitter{getDefaultEmitter()}, _enabled{getDefaultEnabled()},
      _geometry{getDefaultGeometry()}, _geometryType{getDefaultGeometryType()},
      _isActive{}, _lifetimeVariation{getDefaultLifetimeVariation()},
      _maxParticles{getDefaultMaxParticles()},
      _particleLifetime{getDefaultParticleLifetime()},
      _particleSize{getDefaultParticleSize()}, _physics{},
      _texCoord{getDefaultTexCoord()}, _texCoordKey{} {}

ParticleSystem::~ParticleSystem() {
  releaseNodeRefs(_color);
  releaseNodeRefs(_emitter);
  releaseNodeRefs(_geometry);
  releaseNodeRefs(_physics);
  releaseNodeRefs(_texCoord);
}

std::string ParticleSystem::getContainerFieldType() { return "xs:NMTOKEN"; }

SFNode ParticleSystem::getDefaultColor() { return nullptr; }

const std::vector<std::string> &ParticleSystem::acceptableColorNodeTypes() {
  static const std::vector<std::string> types = {"X3DColorNode"};
  return types;
}

void ParticleSystem::setColorUnchecked(const SFNode &value) { _color = value; }

void ParticleSystem::setColorKeyUnchecked(const MFFloat &value) {
  _colorKey = value;
}

SFBool ParticleSystem::getDefaultCreateParticles() { return true; }

SFNode ParticleSystem::getDefaultEmitter() { return nullptr; }

const std::vector<std::string> &ParticleSystem::acceptableEmitterNodeTypes() {
  static const std::vector<std::string> types = {"X3DParticleEmitterNode"};
  return types;
}

void ParticleSystem::setEmitterUnchecked(const SFNode &value) {
  _emitter = value;
}

SFBool ParticleSystem::getDefaultEnabled() { return true; }

SFNode ParticleSystem::getDefaultGeometry() { return nullptr; }

const std::vector<std::string> &ParticleSystem::acceptableGeometryNodeTypes() {
  static const std::vector<std::string> types = {"X3DGeometryNode"};
  return types;
}

void ParticleSystem::setGeometry(const SFNode &value) { _geometry = value; }

void ParticleSystem::setGeometry(SFNode &&value) {
  _geometry = std::move(value);
}

SFString ParticleSystem::getDefaultGeometryType() { return "QUAD"; }

void ParticleSystem::setGeometryTypeUnchecked(const SFString &value) {
  _geometryType = value;
}

SFFloat ParticleSystem::getDefaultLifetimeVariation() { return 0.25f; }

void ParticleSystem::validateLifetimeVariation(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("lifetimeVariation must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("lifetimeVariation must be at most 1");
}

void ParticleSystem::setLifetimeVariation(const SFFloat &value) {
  validateLifetimeVariation(value);
  setLifetimeVariationUnchecked(value);
}

void ParticleSystem::setLifetimeVariationUnchecked(const SFFloat &value) {
  _lifetimeVariation = value;
}

SFInt32 ParticleSystem::getDefaultMaxParticles() { return 200; }

void ParticleSystem::validateMaxParticles(const SFInt32 &value) {
  if (value < 0)
    throw std::out_of_range("maxParticles must be at least 0");
}

void ParticleSystem::setMaxParticles(const SFInt32 &value) {
  validateMaxParticles(value);
  setMaxParticlesUnchecked(value);
}

void ParticleSystem::setMaxParticlesUnchecked(const SFInt32 &value) {
  _maxParticles = value;
}

SFFloat ParticleSystem::getDefaultParticleLifetime() { return 5; }

void ParticleSystem::validateParticleLifetime(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("particleLifetime must be at least 0");
}

void ParticleSystem::setParticleLifetime(const SFFloat &value) {
  validateParticleLifetime(value);
  setParticleLifetimeUnchecked(value);
}

void ParticleSystem::setParticleLifetimeUnchecked(const SFFloat &value) {
  _particleLifetime = value;
}

SFVec2f ParticleSystem::getDefaultParticleSize() {
  return SFVec2f{0.02f, 0.02f};
}

void ParticleSystem::validateParticleSize(const SFVec2f &value) {
  if (value.x < 0.0f)
    throw std::out_of_range("particleSize.x must be at least 0");

  if (value.y < 0.0f)
    throw std::out_of_range("particleSize.y must be at least 0");
}

void ParticleSystem::setParticleSize(const SFVec2f &value) {
  validateParticleSize(value);
  setParticleSizeUnchecked(value);
}

void ParticleSystem::setParticleSizeUnchecked(const SFVec2f &value) {
  _particleSize = value;
}

void ParticleSystem::setParticleSize(SFVec2f &&value) {
  validateParticleSize(value);
  _particleSize = std::move(value);
}

const std::vector<std::string> &ParticleSystem::acceptablePhysicsNodeTypes() {
  static const std::vector<std::string> types = {"X3DParticlePhysicsModelNode"};
  return types;
}

void ParticleSystem::setPhysicsUnchecked(const MFNode &value) {
  _physics = value;
}

SFNode ParticleSystem::getDefaultTexCoord() { return nullptr; }

const std::vector<std::string> &ParticleSystem::acceptableTexCoordNodeTypes() {
  static const std::vector<std::string> types = {"TextureCoordinate",
                                                 "TextureCoordinateGenerator"};
  return types;
}

void ParticleSystem::setTexCoordUnchecked(const SFNode &value) {
  _texCoord = value;
}

void ParticleSystem::setTexCoordKeyUnchecked(const MFFloat &value) {
  _texCoordKey = value;
}

std::string ParticleSystem::nodeTypeName() const { return "ParticleSystem"; }

std::string ParticleSystem::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion ParticleSystem::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &ParticleSystem::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "appearance", X3DFieldType::SFNode, AccessType::InputOutput,
        "appearance",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ParticleSystem>(n).X3DShapeNode::getAppearance());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ParticleSystem>(n).X3DShapeNode::setAppearance(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ParticleSystem>(n).X3DShapeNode::getAppearance(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "bboxCenter", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ParticleSystem>(n).X3DShapeNode::getBboxCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ParticleSystem>(n).X3DShapeNode::setBboxCenterUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ParticleSystem>(n).X3DShapeNode::getBboxCenter(),
              &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "bboxDisplay", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ParticleSystem>(n).X3DShapeNode::getBboxDisplay());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ParticleSystem>(n).X3DShapeNode::setBboxDisplay(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ParticleSystem>(n).X3DShapeNode::getBboxDisplay(),
              &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bboxSize", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ParticleSystem>(n).X3DShapeNode::getBboxSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ParticleSystem>(n).X3DShapeNode::setBboxSizeUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ParticleSystem>(n).X3DShapeNode::getBboxSize(),
              &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "castShadow", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ParticleSystem>(n).X3DShapeNode::getCastShadow());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ParticleSystem>(n).X3DShapeNode::setCastShadow(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ParticleSystem>(n).X3DShapeNode::getCastShadow(),
              &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "color", X3DFieldType::SFNode, AccessType::InitializeOnly, "color",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ParticleSystem>(n).getColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ParticleSystem>(n).setColorUnchecked(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ParticleSystem>(n).getColor(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "colorKey", X3DFieldType::MFFloat, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ParticleSystem>(n).getColorKey());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ParticleSystem>(n).setColorKeyUnchecked(
              std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ParticleSystem>(n).getColorKey(),
                  &typeid(MFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "createParticles", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ParticleSystem>(n).getCreateParticles());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ParticleSystem>(n).setCreateParticles(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ParticleSystem>(n).getCreateParticles(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "emitter", X3DFieldType::SFNode, AccessType::InitializeOnly, "emitter",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ParticleSystem>(n).getEmitter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ParticleSystem>(n).setEmitterUnchecked(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ParticleSystem>(n).getEmitter(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ParticleSystem>(n).getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ParticleSystem>(n).setEnabled(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ParticleSystem>(n).getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "geometry", X3DFieldType::SFNode, AccessType::InputOutput, "geometry",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ParticleSystem>(n).getGeometry());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ParticleSystem>(n).setGeometry(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ParticleSystem>(n).getGeometry(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "geometryType", X3DFieldType::SFString, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ParticleSystem>(n).getGeometryType());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ParticleSystem>(n).setGeometryTypeUnchecked(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ParticleSystem>(n).getGeometryType(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ParticleSystem>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ParticleSystem>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ParticleSystem>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "isActive", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ParticleSystem>(n).getIsActive());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ParticleSystem>(n).emitIsActive(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ParticleSystem>(n).getIsActive(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "lifetimeVariation", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ParticleSystem>(n).getLifetimeVariation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ParticleSystem>(n).setLifetimeVariationUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ParticleSystem>(n).getLifetimeVariation(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "maxParticles", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ParticleSystem>(n).getMaxParticles());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ParticleSystem>(n).setMaxParticlesUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ParticleSystem>(n).getMaxParticles(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ParticleSystem>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ParticleSystem>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ParticleSystem>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "particleLifetime", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ParticleSystem>(n).getParticleLifetime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ParticleSystem>(n).setParticleLifetimeUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ParticleSystem>(n).getParticleLifetime(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "particleSize", X3DFieldType::SFVec2f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ParticleSystem>(n).getParticleSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ParticleSystem>(n).setParticleSizeUnchecked(
              std::any_cast<SFVec2f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ParticleSystem>(n).getParticleSize(),
                  &typeid(SFVec2f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "physics", X3DFieldType::MFNode, AccessType::InitializeOnly, "physics",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ParticleSystem>(n).getPhysics());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ParticleSystem>(n).setPhysicsUnchecked(
              std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ParticleSystem>(n).getPhysics(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "texCoord", X3DFieldType::SFNode, AccessType::InitializeOnly,
        "texCoord",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ParticleSystem>(n).getTexCoord());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ParticleSystem>(n).setTexCoordUnchecked(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ParticleSystem>(n).getTexCoord(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "texCoordKey", X3DFieldType::MFFloat, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ParticleSystem>(n).getTexCoordKey());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ParticleSystem>(n).setTexCoordKeyUnchecked(
              std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ParticleSystem>(n).getTexCoordKey(),
                  &typeid(MFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "visible", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ParticleSystem>(n).X3DShapeNode::getVisible());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ParticleSystem>(n).X3DShapeNode::setVisible(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ParticleSystem>(n).X3DShapeNode::getVisible(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ParticleSystem>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ParticleSystem>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ParticleSystem>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ParticleSystem>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ParticleSystem>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ParticleSystem>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ParticleSystem>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ParticleSystem>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ParticleSystem>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ParticleSystem>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ParticleSystem>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ParticleSystem>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ParticleSystem>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ParticleSystem>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ParticleSystem>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void ParticleSystem::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void ParticleSystem::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesColorKey(getColorKey(), nodeTypeName(), getDEF(), out);

  checkRangesLifetimeVariation(getLifetimeVariation(), nodeTypeName(), getDEF(),
                               out);

  checkRangesMaxParticles(getMaxParticles(), nodeTypeName(), getDEF(), out);

  checkRangesParticleLifetime(getParticleLifetime(), nodeTypeName(), getDEF(),
                              out);

  checkRangesParticleSize(getParticleSize(), nodeTypeName(), getDEF(), out);

  checkRangesTexCoordKey(getTexCoordKey(), nodeTypeName(), getDEF(), out);
}

void ParticleSystem::checkRangesColorKey(const MFFloat &value,
                                         const std::string &nodeType,
                                         const std::string &defName,
                                         std::vector<RangeDiagnostic> &out) {
  for (const auto &v : value) {

    if (v < 0.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "colorKey",
          x3d::core::rangeDetail("colorKey", v, "must be at least 0")});
  }
}

void ParticleSystem::checkRangesLifetimeVariation(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "lifetimeVariation",
                        x3d::core::rangeDetail("lifetimeVariation", value,
                                               "must be at least 0")});
  if (value > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "lifetimeVariation",
                        x3d::core::rangeDetail("lifetimeVariation", value,
                                               "must be at most 1")});
}

void ParticleSystem::checkRangesMaxParticles(
    const SFInt32 &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "maxParticles",
        x3d::core::rangeDetail("maxParticles", value, "must be at least 0")});
}

void ParticleSystem::checkRangesParticleLifetime(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "particleLifetime",
                        x3d::core::rangeDetail("particleLifetime", value,
                                               "must be at least 0")});
}

void ParticleSystem::checkRangesParticleSize(
    const SFVec2f &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value.x < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "particleSize",
                        x3d::core::rangeDetail("particleSize.x", value.x,
                                               "must be at least 0")});

  if (value.y < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "particleSize",
                        x3d::core::rangeDetail("particleSize.y", value.y,
                                               "must be at least 0")});
}

void ParticleSystem::checkRangesTexCoordKey(const MFFloat &value,
                                            const std::string &nodeType,
                                            const std::string &defName,
                                            std::vector<RangeDiagnostic> &out) {
  for (const auto &v : value) {

    if (v < 0.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "texCoordKey",
          x3d::core::rangeDetail("texCoordKey", v, "must be at least 0")});
  }
}

namespace factory_detail {
std::shared_ptr<X3DNode> createParticleSystem() {
  return std::make_shared<ParticleSystem>();
}

static void cloneFields(const ParticleSystem &src, ParticleSystem &dst,
                        Remap &remap) {
  dst.X3DShapeNode::setAppearance(remap(src.X3DShapeNode::getAppearance()));
  dst.X3DShapeNode::setBboxCenterUnchecked(src.X3DShapeNode::getBboxCenter());
  dst.X3DShapeNode::setBboxDisplay(src.X3DShapeNode::getBboxDisplay());
  dst.X3DShapeNode::setBboxSizeUnchecked(src.X3DShapeNode::getBboxSize());
  dst.X3DShapeNode::setCastShadow(src.X3DShapeNode::getCastShadow());
  dst.setColorUnchecked(remap(src.getColor()));
  dst.shareColorKey(src);
  dst.setCreateParticles(src.getCreateParticles());
  dst.setEmitterUnchecked(remap(src.getEmitter()));
  dst.setEnabled(src.getEnabled());
  dst.setGeometry(remap(src.getGeometry()));
  dst.setGeometryTypeUnchecked(src.getGeometryType());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.emitIsActive(src.getIsActive());
  dst.setLifetimeVariationUnchecked(src.getLifetimeVariation());
  dst.setMaxParticlesUnchecked(src.getMaxParticles());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setParticleLifetimeUnchecked(src.getParticleLifetime());
  dst.setParticleSizeUnchecked(src.getParticleSize());
  dst.setPhysicsUnchecked(remap(src.getPhysics()));
  dst.setTexCoordUnchecked(remap(src.getTexCoord()));
  dst.shareTexCoordKey(src);
  dst.X3DShapeNode::setVisible(src.X3DShapeNode::getVisible());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneParticleSystem(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(ParticleSystem))
    return nullptr;
  auto dst = std::make_shared<ParticleSystem>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const ParticleSystem>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
