#include "x3d/nodes/EspduTransform.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

EspduTransform::EspduTransform()
    : _address{getDefaultAddress()}, _applicationID{getDefaultApplicationID()},
      _articulationParameterArray{},
      _articulationParameterChangeIndicatorArray{},
      _articulationParameterCount{getDefaultArticulationParameterCount()},
      _articulationParameterDesignatorArray{},
      _articulationParameterIdPartAttachedToArray{},
      _articulationParameterTypeArray{}, _articulationParameterValue0_changed{},
      _articulationParameterValue1_changed{},
      _articulationParameterValue2_changed{},
      _articulationParameterValue3_changed{},
      _articulationParameterValue4_changed{},
      _articulationParameterValue5_changed{},
      _articulationParameterValue6_changed{},
      _articulationParameterValue7_changed{}, _center{getDefaultCenter()},
      _collideTime{-1.0}, _collisionType{getDefaultCollisionType()},
      _deadReckoning{getDefaultDeadReckoning()}, _description{},
      _detonateTime{-1.0}, _detonationLocation{getDefaultDetonationLocation()},
      _detonationRelativeLocation{getDefaultDetonationRelativeLocation()},
      _detonationResult{getDefaultDetonationResult()},
      _enabled{getDefaultEnabled()},
      _entityCategory{getDefaultEntityCategory()},
      _entityCountry{getDefaultEntityCountry()},
      _entityDomain{getDefaultEntityDomain()},
      _entityExtra{getDefaultEntityExtra()}, _entityID{getDefaultEntityID()},
      _entityKind{getDefaultEntityKind()},
      _entitySpecific{getDefaultEntitySpecific()},
      _entitySubcategory{getDefaultEntitySubcategory()},
      _eventApplicationID{getDefaultEventApplicationID()},
      _eventEntityID{getDefaultEventEntityID()},
      _eventNumber{getDefaultEventNumber()},
      _eventSiteID{getDefaultEventSiteID()}, _fired1{getDefaultFired1()},
      _fired2{getDefaultFired2()}, _firedTime{-1.0},
      _fireMissionIndex{getDefaultFireMissionIndex()},
      _firingRange{getDefaultFiringRange()},
      _firingRate{getDefaultFiringRate()}, _forceID{getDefaultForceID()},
      _fuse{getDefaultFuse()}, _geoCoords{getDefaultGeoCoords()},
      _geoSystem{getDefaultGeoSystem()}, _isActive{}, _isCollided{},
      _isDetonated{}, _isNetworkReader{}, _isNetworkWriter{},
      _isRtpHeaderHeard{}, _isStandAlone{},
      _linearAcceleration{getDefaultLinearAcceleration()},
      _linearVelocity{getDefaultLinearVelocity()}, _marking{},
      _multicastRelayHost{},
      _multicastRelayPort{getDefaultMulticastRelayPort()},
      _munitionApplicationID{getDefaultMunitionApplicationID()},
      _munitionEndPoint{getDefaultMunitionEndPoint()},
      _munitionEntityID{getDefaultMunitionEntityID()},
      _munitionQuantity{getDefaultMunitionQuantity()},
      _munitionSiteID{getDefaultMunitionSiteID()},
      _munitionStartPoint{getDefaultMunitionStartPoint()},
      _port{getDefaultPort()}, _readInterval{getDefaultReadInterval()},
      _rotation{getDefaultRotation()},
      _rtpHeaderExpected{getDefaultRtpHeaderExpected()},
      _scale{getDefaultScale()},
      _scaleOrientation{getDefaultScaleOrientation()},
      _siteID{getDefaultSiteID()}, _timestamp{-1.0},
      _translation{getDefaultTranslation()}, _warhead{getDefaultWarhead()},
      _writeInterval{getDefaultWriteInterval()} {}

EspduTransform::~EspduTransform() = default;

std::string EspduTransform::getContainerFieldType() { return "xs:NMTOKEN"; }

SFString EspduTransform::getDefaultAddress() { return "localhost"; }

void EspduTransform::setAddress(const SFString &value) { _address = value; }

void EspduTransform::setAddress(SFString &&value) {
  _address = std::move(value);
}

SFInt32 EspduTransform::getDefaultApplicationID() { return 0; }

void EspduTransform::setArticulationParameterArray(const MFFloat &value) {
  _articulationParameterArray = value;
}

void EspduTransform::setArticulationParameterArray(MFFloat &&value) {
  _articulationParameterArray = std::move(value);
}

void EspduTransform::setArticulationParameterChangeIndicatorArray(
    const MFInt32 &value) {
  _articulationParameterChangeIndicatorArray = value;
}

void EspduTransform::setArticulationParameterChangeIndicatorArray(
    MFInt32 &&value) {
  _articulationParameterChangeIndicatorArray = std::move(value);
}

SFInt32 EspduTransform::getDefaultArticulationParameterCount() { return 0; }

void EspduTransform::setArticulationParameterDesignatorArray(
    const MFInt32 &value) {
  _articulationParameterDesignatorArray = value;
}

void EspduTransform::setArticulationParameterDesignatorArray(MFInt32 &&value) {
  _articulationParameterDesignatorArray = std::move(value);
}

void EspduTransform::setArticulationParameterIdPartAttachedToArray(
    const MFInt32 &value) {
  _articulationParameterIdPartAttachedToArray = value;
}

void EspduTransform::setArticulationParameterIdPartAttachedToArray(
    MFInt32 &&value) {
  _articulationParameterIdPartAttachedToArray = std::move(value);
}

void EspduTransform::setArticulationParameterTypeArray(const MFInt32 &value) {
  _articulationParameterTypeArray = value;
}

void EspduTransform::setArticulationParameterTypeArray(MFInt32 &&value) {
  _articulationParameterTypeArray = std::move(value);
}

SFVec3f EspduTransform::getDefaultCenter() { return SFVec3f{0, 0, 0}; }

SFInt32 EspduTransform::getDefaultCollisionType() { return 0; }

SFInt32 EspduTransform::getDefaultDeadReckoning() { return 0; }

void EspduTransform::setDescription(const SFString &value) {
  _description = value;
}

void EspduTransform::setDescription(SFString &&value) {
  _description = std::move(value);
}

SFVec3f EspduTransform::getDefaultDetonationLocation() {
  return SFVec3f{0, 0, 0};
}

SFVec3f EspduTransform::getDefaultDetonationRelativeLocation() {
  return SFVec3f{0, 0, 0};
}

SFInt32 EspduTransform::getDefaultDetonationResult() { return 0; }

SFBool EspduTransform::getDefaultEnabled() { return true; }

SFInt32 EspduTransform::getDefaultEntityCategory() { return 0; }

SFInt32 EspduTransform::getDefaultEntityCountry() { return 0; }

SFInt32 EspduTransform::getDefaultEntityDomain() { return 0; }

SFInt32 EspduTransform::getDefaultEntityExtra() { return 0; }

SFInt32 EspduTransform::getDefaultEntityID() { return 0; }

SFInt32 EspduTransform::getDefaultEntityKind() { return 0; }

SFInt32 EspduTransform::getDefaultEntitySpecific() { return 0; }

SFInt32 EspduTransform::getDefaultEntitySubcategory() { return 0; }

SFInt32 EspduTransform::getDefaultEventApplicationID() { return 0; }

SFInt32 EspduTransform::getDefaultEventEntityID() { return 0; }

SFInt32 EspduTransform::getDefaultEventNumber() { return 0; }

SFInt32 EspduTransform::getDefaultEventSiteID() { return 0; }

SFBool EspduTransform::getDefaultFired1() { return false; }

SFBool EspduTransform::getDefaultFired2() { return false; }

SFInt32 EspduTransform::getDefaultFireMissionIndex() { return 0; }

SFFloat EspduTransform::getDefaultFiringRange() { return 0; }

SFInt32 EspduTransform::getDefaultFiringRate() { return 0; }

SFInt32 EspduTransform::getDefaultForceID() { return 0; }

SFInt32 EspduTransform::getDefaultFuse() { return 0; }

SFVec3d EspduTransform::getDefaultGeoCoords() { return SFVec3d{0, 0, 0}; }

MFString EspduTransform::getDefaultGeoSystem() {
  return std::vector<std::string>{"GD", "WE"};
}

void EspduTransform::setGeoSystemUnchecked(const MFString &value) {
  _geoSystem = value;
}

SFVec3f EspduTransform::getDefaultLinearAcceleration() {
  return SFVec3f{0, 0, 0};
}

SFVec3f EspduTransform::getDefaultLinearVelocity() { return SFVec3f{0, 0, 0}; }

void EspduTransform::setMarking(const SFString &value) { _marking = value; }

void EspduTransform::setMarking(SFString &&value) {
  _marking = std::move(value);
}

void EspduTransform::setMulticastRelayHost(const SFString &value) {
  _multicastRelayHost = value;
}

void EspduTransform::setMulticastRelayHost(SFString &&value) {
  _multicastRelayHost = std::move(value);
}

SFInt32 EspduTransform::getDefaultMulticastRelayPort() { return 0; }

SFInt32 EspduTransform::getDefaultMunitionApplicationID() { return 0; }

SFVec3f EspduTransform::getDefaultMunitionEndPoint() {
  return SFVec3f{0, 0, 0};
}

SFInt32 EspduTransform::getDefaultMunitionEntityID() { return 0; }

SFInt32 EspduTransform::getDefaultMunitionQuantity() { return 0; }

SFInt32 EspduTransform::getDefaultMunitionSiteID() { return 0; }

SFVec3f EspduTransform::getDefaultMunitionStartPoint() {
  return SFVec3f{0, 0, 0};
}

NetworkModeChoices EspduTransform::getDefaultNetworkMode() {
  return NetworkModeChoices::STANDALONE;
}

SFInt32 EspduTransform::getDefaultPort() { return 0; }

SFTime EspduTransform::getDefaultReadInterval() { return 0.1; }

void EspduTransform::validateReadInterval(const SFTime &value) {
  if (value < 0)
    throw std::out_of_range("readInterval below minimum of 0");
}

void EspduTransform::setReadInterval(const SFTime &value) {
  validateReadInterval(value);
  setReadIntervalUnchecked(value);
}

void EspduTransform::setReadIntervalUnchecked(const SFTime &value) {
  _readInterval = value;
}

void EspduTransform::setReadInterval(SFTime &&value) {
  validateReadInterval(value);
  _readInterval = std::move(value);
}

SFRotation EspduTransform::getDefaultRotation() {
  return SFRotation{0, 0, 1, 0};
}

SFBool EspduTransform::getDefaultRtpHeaderExpected() { return false; }

SFVec3f EspduTransform::getDefaultScale() { return SFVec3f{1, 1, 1}; }

SFRotation EspduTransform::getDefaultScaleOrientation() {
  return SFRotation{0, 0, 1, 0};
}

void EspduTransform::onSet_articulationParameterValue0(const SFFloat &value) {
  if (_onSet_articulationParameterValue0Handler)
    _onSet_articulationParameterValue0Handler(value);
}

void EspduTransform::setOnSet_articulationParameterValue0Handler(
    std::function<void(const SFFloat &)> handler) {
  _onSet_articulationParameterValue0Handler = std::move(handler);
}

void EspduTransform::onSet_articulationParameterValue1(const SFFloat &value) {
  if (_onSet_articulationParameterValue1Handler)
    _onSet_articulationParameterValue1Handler(value);
}

void EspduTransform::setOnSet_articulationParameterValue1Handler(
    std::function<void(const SFFloat &)> handler) {
  _onSet_articulationParameterValue1Handler = std::move(handler);
}

void EspduTransform::onSet_articulationParameterValue2(const SFFloat &value) {
  if (_onSet_articulationParameterValue2Handler)
    _onSet_articulationParameterValue2Handler(value);
}

void EspduTransform::setOnSet_articulationParameterValue2Handler(
    std::function<void(const SFFloat &)> handler) {
  _onSet_articulationParameterValue2Handler = std::move(handler);
}

void EspduTransform::onSet_articulationParameterValue3(const SFFloat &value) {
  if (_onSet_articulationParameterValue3Handler)
    _onSet_articulationParameterValue3Handler(value);
}

void EspduTransform::setOnSet_articulationParameterValue3Handler(
    std::function<void(const SFFloat &)> handler) {
  _onSet_articulationParameterValue3Handler = std::move(handler);
}

void EspduTransform::onSet_articulationParameterValue4(const SFFloat &value) {
  if (_onSet_articulationParameterValue4Handler)
    _onSet_articulationParameterValue4Handler(value);
}

void EspduTransform::setOnSet_articulationParameterValue4Handler(
    std::function<void(const SFFloat &)> handler) {
  _onSet_articulationParameterValue4Handler = std::move(handler);
}

void EspduTransform::onSet_articulationParameterValue5(const SFFloat &value) {
  if (_onSet_articulationParameterValue5Handler)
    _onSet_articulationParameterValue5Handler(value);
}

void EspduTransform::setOnSet_articulationParameterValue5Handler(
    std::function<void(const SFFloat &)> handler) {
  _onSet_articulationParameterValue5Handler = std::move(handler);
}

void EspduTransform::onSet_articulationParameterValue6(const SFFloat &value) {
  if (_onSet_articulationParameterValue6Handler)
    _onSet_articulationParameterValue6Handler(value);
}

void EspduTransform::setOnSet_articulationParameterValue6Handler(
    std::function<void(const SFFloat &)> handler) {
  _onSet_articulationParameterValue6Handler = std::move(handler);
}

void EspduTransform::onSet_articulationParameterValue7(const SFFloat &value) {
  if (_onSet_articulationParameterValue7Handler)
    _onSet_articulationParameterValue7Handler(value);
}

void EspduTransform::setOnSet_articulationParameterValue7Handler(
    std::function<void(const SFFloat &)> handler) {
  _onSet_articulationParameterValue7Handler = std::move(handler);
}

SFInt32 EspduTransform::getDefaultSiteID() { return 0; }

SFVec3f EspduTransform::getDefaultTranslation() { return SFVec3f{0, 0, 0}; }

SFInt32 EspduTransform::getDefaultWarhead() { return 0; }

SFTime EspduTransform::getDefaultWriteInterval() { return 1.0; }

void EspduTransform::validateWriteInterval(const SFTime &value) {
  if (value < 0)
    throw std::out_of_range("writeInterval below minimum of 0");
}

void EspduTransform::setWriteInterval(const SFTime &value) {
  validateWriteInterval(value);
  setWriteIntervalUnchecked(value);
}

void EspduTransform::setWriteIntervalUnchecked(const SFTime &value) {
  _writeInterval = value;
}

void EspduTransform::setWriteInterval(SFTime &&value) {
  validateWriteInterval(value);
  _writeInterval = std::move(value);
}

std::string EspduTransform::nodeTypeName() const { return "EspduTransform"; }

std::string EspduTransform::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion EspduTransform::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &EspduTransform::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(
        FieldInfo{"addChildren", X3DFieldType::MFNode, AccessType::InputOnly,
                  "addChildren",

                  nullptr,

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<EspduTransform>(n).X3DGroupingNode::onAddChildren(
                        std::any_cast<MFNode>(v));
                  },

                  nullptr, nullptr

                  ,

                  nullptr,

                  X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "address", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getAddress());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setAddress(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getAddress(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "applicationID", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getApplicationID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setApplicationID(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getApplicationID(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(
        FieldInfo{"articulationParameterArray", X3DFieldType::MFFloat,
                  AccessType::InputOutput, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const EspduTransform>(n)
                                        .getArticulationParameterArray());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<EspduTransform>(n).setArticulationParameterArray(
                        std::any_cast<MFFloat>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const EspduTransform>(n)
                                 .getArticulationParameterArray(),
                            &typeid(MFFloat)};
                  },

                  X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "articulationParameterChangeIndicatorArray", X3DFieldType::MFInt32,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n)
                              .getArticulationParameterChangeIndicatorArray());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n)
              .setArticulationParameterChangeIndicatorArray(
                  std::any_cast<MFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n)
                       .getArticulationParameterChangeIndicatorArray(),
                  &typeid(MFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(
        FieldInfo{"articulationParameterCount", X3DFieldType::SFInt32,
                  AccessType::InputOutput, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const EspduTransform>(n)
                                        .getArticulationParameterCount());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<EspduTransform>(n).setArticulationParameterCount(
                        std::any_cast<SFInt32>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const EspduTransform>(n)
                                 .getArticulationParameterCount(),
                            &typeid(SFInt32)};
                  },

                  X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "articulationParameterDesignatorArray", X3DFieldType::MFInt32,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n)
                              .getArticulationParameterDesignatorArray());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setArticulationParameterDesignatorArray(
              std::any_cast<MFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n)
                       .getArticulationParameterDesignatorArray(),
                  &typeid(MFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "articulationParameterIdPartAttachedToArray", X3DFieldType::MFInt32,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n)
                              .getArticulationParameterIdPartAttachedToArray());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n)
              .setArticulationParameterIdPartAttachedToArray(
                  std::any_cast<MFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n)
                       .getArticulationParameterIdPartAttachedToArray(),
                  &typeid(MFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "articulationParameterTypeArray", X3DFieldType::MFInt32,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n)
                              .getArticulationParameterTypeArray());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setArticulationParameterTypeArray(
              std::any_cast<MFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n)
                       .getArticulationParameterTypeArray(),
                  &typeid(MFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "articulationParameterValue0_changed", X3DFieldType::SFFloat,
        AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n)
                              .getArticulationParameterValue0_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).emitArticulationParameterValue0_changed(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n)
                       .getArticulationParameterValue0_changed(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "articulationParameterValue1_changed", X3DFieldType::SFFloat,
        AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n)
                              .getArticulationParameterValue1_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).emitArticulationParameterValue1_changed(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n)
                       .getArticulationParameterValue1_changed(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "articulationParameterValue2_changed", X3DFieldType::SFFloat,
        AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n)
                              .getArticulationParameterValue2_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).emitArticulationParameterValue2_changed(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n)
                       .getArticulationParameterValue2_changed(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "articulationParameterValue3_changed", X3DFieldType::SFFloat,
        AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n)
                              .getArticulationParameterValue3_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).emitArticulationParameterValue3_changed(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n)
                       .getArticulationParameterValue3_changed(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "articulationParameterValue4_changed", X3DFieldType::SFFloat,
        AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n)
                              .getArticulationParameterValue4_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).emitArticulationParameterValue4_changed(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n)
                       .getArticulationParameterValue4_changed(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "articulationParameterValue5_changed", X3DFieldType::SFFloat,
        AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n)
                              .getArticulationParameterValue5_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).emitArticulationParameterValue5_changed(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n)
                       .getArticulationParameterValue5_changed(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "articulationParameterValue6_changed", X3DFieldType::SFFloat,
        AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n)
                              .getArticulationParameterValue6_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).emitArticulationParameterValue6_changed(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n)
                       .getArticulationParameterValue6_changed(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "articulationParameterValue7_changed", X3DFieldType::SFFloat,
        AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n)
                              .getArticulationParameterValue7_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).emitArticulationParameterValue7_changed(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n)
                       .getArticulationParameterValue7_changed(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "bboxCenter", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n)
                              .X3DGroupingNode::getBboxCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).X3DGroupingNode::setBboxCenterUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n)
                       .X3DGroupingNode::getBboxCenter(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "bboxDisplay", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n)
                              .X3DGroupingNode::getBboxDisplay());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).X3DGroupingNode::setBboxDisplay(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n)
                       .X3DGroupingNode::getBboxDisplay(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bboxSize", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EspduTransform>(n).X3DGroupingNode::getBboxSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).X3DGroupingNode::setBboxSizeUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const EspduTransform>(n).X3DGroupingNode::getBboxSize(),
              &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "center", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setCenter(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getCenter(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "children", X3DFieldType::MFNode, AccessType::InputOutput, "children",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EspduTransform>(n).X3DGroupingNode::getChildren());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).X3DGroupingNode::setChildren(
              std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const EspduTransform>(n).X3DGroupingNode::getChildren(),
              &typeid(MFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "collideTime", X3DFieldType::SFTime, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getCollideTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).emitCollideTime(std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getCollideTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "collisionType", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getCollisionType());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setCollisionType(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getCollisionType(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "deadReckoning", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getDeadReckoning());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setDeadReckoning(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getDeadReckoning(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "detonateTime", X3DFieldType::SFTime, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getDetonateTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).emitDetonateTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getDetonateTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "detonationLocation", X3DFieldType::SFVec3f, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EspduTransform>(n).getDetonationLocation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setDetonationLocation(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getDetonationLocation(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(
        FieldInfo{"detonationRelativeLocation", X3DFieldType::SFVec3f,
                  AccessType::InputOutput, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const EspduTransform>(n)
                                        .getDetonationRelativeLocation());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<EspduTransform>(n).setDetonationRelativeLocation(
                        std::any_cast<SFVec3f>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const EspduTransform>(n)
                                 .getDetonationRelativeLocation(),
                            &typeid(SFVec3f)};
                  },

                  X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "detonationResult", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EspduTransform>(n).getDetonationResult());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setDetonationResult(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getDetonationResult(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setEnabled(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "entityCategory", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EspduTransform>(n).getEntityCategory());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setEntityCategory(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getEntityCategory(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "entityCountry", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getEntityCountry());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setEntityCountry(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getEntityCountry(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "entityDomain", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getEntityDomain());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setEntityDomain(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getEntityDomain(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "entityExtra", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getEntityExtra());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setEntityExtra(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getEntityExtra(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "entityID", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getEntityID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setEntityID(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getEntityID(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "entityKind", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getEntityKind());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setEntityKind(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getEntityKind(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "entitySpecific", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EspduTransform>(n).getEntitySpecific());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setEntitySpecific(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getEntitySpecific(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "entitySubcategory", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EspduTransform>(n).getEntitySubcategory());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setEntitySubcategory(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getEntitySubcategory(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "eventApplicationID", X3DFieldType::SFInt32, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EspduTransform>(n).getEventApplicationID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setEventApplicationID(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getEventApplicationID(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "eventEntityID", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getEventEntityID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setEventEntityID(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getEventEntityID(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "eventNumber", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getEventNumber());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setEventNumber(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getEventNumber(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "eventSiteID", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getEventSiteID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setEventSiteID(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getEventSiteID(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "fired1", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getFired1());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setFired1(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getFired1(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "fired2", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getFired2());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setFired2(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getFired2(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "firedTime", X3DFieldType::SFTime, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getFiredTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).emitFiredTime(std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getFiredTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "fireMissionIndex", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EspduTransform>(n).getFireMissionIndex());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setFireMissionIndex(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getFireMissionIndex(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "firingRange", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getFiringRange());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setFiringRange(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getFiringRange(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "firingRate", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getFiringRate());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setFiringRate(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getFiringRate(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "forceID", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getForceID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setForceID(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getForceID(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "fuse", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getFuse());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setFuse(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getFuse(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "geoCoords", X3DFieldType::SFVec3d, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getGeoCoords());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setGeoCoords(std::any_cast<SFVec3d>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getGeoCoords(),
                  &typeid(SFVec3d)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "geoSystem", X3DFieldType::MFString, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getGeoSystem());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setGeoSystemUnchecked(
              std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getGeoSystem(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isActive", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getIsActive());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).emitIsActive(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getIsActive(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isCollided", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getIsCollided());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).emitIsCollided(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getIsCollided(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isDetonated", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getIsDetonated());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).emitIsDetonated(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getIsDetonated(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isNetworkReader", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EspduTransform>(n).getIsNetworkReader());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).emitIsNetworkReader(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getIsNetworkReader(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isNetworkWriter", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EspduTransform>(n).getIsNetworkWriter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).emitIsNetworkWriter(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getIsNetworkWriter(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isRtpHeaderHeard", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EspduTransform>(n).getIsRtpHeaderHeard());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).emitIsRtpHeaderHeard(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getIsRtpHeaderHeard(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isStandAlone", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getIsStandAlone());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).emitIsStandAlone(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getIsStandAlone(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "linearAcceleration", X3DFieldType::SFVec3f, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EspduTransform>(n).getLinearAcceleration());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setLinearAcceleration(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getLinearAcceleration(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "linearVelocity", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EspduTransform>(n).getLinearVelocity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setLinearVelocity(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getLinearVelocity(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "marking", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getMarking());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setMarking(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getMarking(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EspduTransform>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "multicastRelayHost", X3DFieldType::SFString, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EspduTransform>(n).getMulticastRelayHost());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setMulticastRelayHost(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getMulticastRelayHost(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "multicastRelayPort", X3DFieldType::SFInt32, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EspduTransform>(n).getMulticastRelayPort());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setMulticastRelayPort(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getMulticastRelayPort(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "munitionApplicationID", X3DFieldType::SFInt32, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EspduTransform>(n).getMunitionApplicationID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setMunitionApplicationID(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getMunitionApplicationID(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "munitionEndPoint", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EspduTransform>(n).getMunitionEndPoint());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setMunitionEndPoint(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getMunitionEndPoint(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "munitionEntityID", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EspduTransform>(n).getMunitionEntityID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setMunitionEntityID(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getMunitionEntityID(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "munitionQuantity", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EspduTransform>(n).getMunitionQuantity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setMunitionQuantity(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getMunitionQuantity(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "munitionSiteID", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EspduTransform>(n).getMunitionSiteID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setMunitionSiteID(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getMunitionSiteID(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "munitionStartPoint", X3DFieldType::SFVec3f, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EspduTransform>(n).getMunitionStartPoint());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setMunitionStartPoint(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getMunitionStartPoint(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "networkMode", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getNetworkMode());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setNetworkMode(
              std::any_cast<NetworkModeChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(nodeCast<const EspduTransform>(n).getNetworkMode());
        },

        [](X3DNode &n, const std::string &s) {
          NetworkModeChoices ev;
          if (from_string(s, ev))
            nodeCast<EspduTransform>(n).setNetworkMode(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getNetworkMode(),
                  &typeid(NetworkModeChoices)};
        },

        X3DVersion{3, 0},
        std::span<const char *const>(EnumTokens<NetworkModeChoices>::values)});

    t.push_back(FieldInfo{
        "port", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getPort());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setPort(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getPort(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "readInterval", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getReadInterval());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setReadIntervalUnchecked(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getReadInterval(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "removeChildren", X3DFieldType::MFNode, AccessType::InputOnly,
        "removeChildren",

        nullptr,

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).X3DGroupingNode::onRemoveChildren(
              std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        nullptr,

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "rotation", X3DFieldType::SFRotation, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getRotation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setRotation(std::any_cast<SFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getRotation(),
                  &typeid(SFRotation)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "rtpHeaderExpected", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EspduTransform>(n).getRtpHeaderExpected());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setRtpHeaderExpected(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getRtpHeaderExpected(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "scale", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getScale());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setScale(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getScale(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "scaleOrientation", X3DFieldType::SFRotation, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EspduTransform>(n).getScaleOrientation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setScaleOrientation(
              std::any_cast<SFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getScaleOrientation(),
                  &typeid(SFRotation)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "set_articulationParameterValue0", X3DFieldType::SFFloat,
        AccessType::InputOnly, "",

        nullptr,

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).onSet_articulationParameterValue0(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        nullptr,

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "set_articulationParameterValue1", X3DFieldType::SFFloat,
        AccessType::InputOnly, "",

        nullptr,

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).onSet_articulationParameterValue1(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        nullptr,

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "set_articulationParameterValue2", X3DFieldType::SFFloat,
        AccessType::InputOnly, "",

        nullptr,

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).onSet_articulationParameterValue2(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        nullptr,

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "set_articulationParameterValue3", X3DFieldType::SFFloat,
        AccessType::InputOnly, "",

        nullptr,

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).onSet_articulationParameterValue3(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        nullptr,

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "set_articulationParameterValue4", X3DFieldType::SFFloat,
        AccessType::InputOnly, "",

        nullptr,

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).onSet_articulationParameterValue4(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        nullptr,

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "set_articulationParameterValue5", X3DFieldType::SFFloat,
        AccessType::InputOnly, "",

        nullptr,

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).onSet_articulationParameterValue5(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        nullptr,

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "set_articulationParameterValue6", X3DFieldType::SFFloat,
        AccessType::InputOnly, "",

        nullptr,

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).onSet_articulationParameterValue6(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        nullptr,

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "set_articulationParameterValue7", X3DFieldType::SFFloat,
        AccessType::InputOnly, "",

        nullptr,

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).onSet_articulationParameterValue7(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        nullptr,

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "siteID", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getSiteID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setSiteID(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getSiteID(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "timestamp", X3DFieldType::SFTime, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getTimestamp());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).emitTimestamp(std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getTimestamp(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "translation", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getTranslation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setTranslation(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getTranslation(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "visible", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EspduTransform>(n).X3DGroupingNode::getVisible());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).X3DGroupingNode::setVisible(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const EspduTransform>(n).X3DGroupingNode::getVisible(),
              &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "warhead", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getWarhead());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setWarhead(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getWarhead(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "writeInterval", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).getWriteInterval());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).setWriteIntervalUnchecked(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).getWriteInterval(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EspduTransform>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const EspduTransform>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const EspduTransform>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<EspduTransform>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const EspduTransform>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void EspduTransform::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void EspduTransform::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesReadInterval(getReadInterval(), nodeTypeName(), getDEF(), out);

  checkRangesWriteInterval(getWriteInterval(), nodeTypeName(), getDEF(), out);
}

void EspduTransform::checkRangesReadInterval(
    const SFTime &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{nodeType, defName, "readInterval",
                                  "readInterval below minimum of 0"});
}

void EspduTransform::checkRangesWriteInterval(
    const SFTime &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{nodeType, defName, "writeInterval",
                                  "writeInterval below minimum of 0"});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createEspduTransform() {
  return std::make_shared<EspduTransform>();
}

static void cloneFields(const EspduTransform &src, EspduTransform &dst,
                        Remap &remap) {
  dst.setAddress(src.getAddress());
  dst.setApplicationID(src.getApplicationID());
  dst.setArticulationParameterArray(src.getArticulationParameterArray());
  dst.setArticulationParameterChangeIndicatorArray(
      src.getArticulationParameterChangeIndicatorArray());
  dst.setArticulationParameterCount(src.getArticulationParameterCount());
  dst.setArticulationParameterDesignatorArray(
      src.getArticulationParameterDesignatorArray());
  dst.setArticulationParameterIdPartAttachedToArray(
      src.getArticulationParameterIdPartAttachedToArray());
  dst.setArticulationParameterTypeArray(
      src.getArticulationParameterTypeArray());
  dst.emitArticulationParameterValue0_changed(
      src.getArticulationParameterValue0_changed());
  dst.emitArticulationParameterValue1_changed(
      src.getArticulationParameterValue1_changed());
  dst.emitArticulationParameterValue2_changed(
      src.getArticulationParameterValue2_changed());
  dst.emitArticulationParameterValue3_changed(
      src.getArticulationParameterValue3_changed());
  dst.emitArticulationParameterValue4_changed(
      src.getArticulationParameterValue4_changed());
  dst.emitArticulationParameterValue5_changed(
      src.getArticulationParameterValue5_changed());
  dst.emitArticulationParameterValue6_changed(
      src.getArticulationParameterValue6_changed());
  dst.emitArticulationParameterValue7_changed(
      src.getArticulationParameterValue7_changed());
  dst.X3DGroupingNode::setBboxCenterUnchecked(
      src.X3DGroupingNode::getBboxCenter());
  dst.X3DGroupingNode::setBboxDisplay(src.X3DGroupingNode::getBboxDisplay());
  dst.X3DGroupingNode::setBboxSizeUnchecked(src.X3DGroupingNode::getBboxSize());
  dst.setCenter(src.getCenter());
  dst.X3DGroupingNode::setChildren(remap(src.X3DGroupingNode::getChildren()));
  dst.emitCollideTime(src.getCollideTime());
  dst.setCollisionType(src.getCollisionType());
  dst.setDeadReckoning(src.getDeadReckoning());
  dst.setDescription(src.getDescription());
  dst.emitDetonateTime(src.getDetonateTime());
  dst.setDetonationLocation(src.getDetonationLocation());
  dst.setDetonationRelativeLocation(src.getDetonationRelativeLocation());
  dst.setDetonationResult(src.getDetonationResult());
  dst.setEnabled(src.getEnabled());
  dst.setEntityCategory(src.getEntityCategory());
  dst.setEntityCountry(src.getEntityCountry());
  dst.setEntityDomain(src.getEntityDomain());
  dst.setEntityExtra(src.getEntityExtra());
  dst.setEntityID(src.getEntityID());
  dst.setEntityKind(src.getEntityKind());
  dst.setEntitySpecific(src.getEntitySpecific());
  dst.setEntitySubcategory(src.getEntitySubcategory());
  dst.setEventApplicationID(src.getEventApplicationID());
  dst.setEventEntityID(src.getEventEntityID());
  dst.setEventNumber(src.getEventNumber());
  dst.setEventSiteID(src.getEventSiteID());
  dst.setFired1(src.getFired1());
  dst.setFired2(src.getFired2());
  dst.emitFiredTime(src.getFiredTime());
  dst.setFireMissionIndex(src.getFireMissionIndex());
  dst.setFiringRange(src.getFiringRange());
  dst.setFiringRate(src.getFiringRate());
  dst.setForceID(src.getForceID());
  dst.setFuse(src.getFuse());
  dst.setGeoCoords(src.getGeoCoords());
  dst.setGeoSystemUnchecked(src.getGeoSystem());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.emitIsActive(src.getIsActive());
  dst.emitIsCollided(src.getIsCollided());
  dst.emitIsDetonated(src.getIsDetonated());
  dst.emitIsNetworkReader(src.getIsNetworkReader());
  dst.emitIsNetworkWriter(src.getIsNetworkWriter());
  dst.emitIsRtpHeaderHeard(src.getIsRtpHeaderHeard());
  dst.emitIsStandAlone(src.getIsStandAlone());
  dst.setLinearAcceleration(src.getLinearAcceleration());
  dst.setLinearVelocity(src.getLinearVelocity());
  dst.setMarking(src.getMarking());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setMulticastRelayHost(src.getMulticastRelayHost());
  dst.setMulticastRelayPort(src.getMulticastRelayPort());
  dst.setMunitionApplicationID(src.getMunitionApplicationID());
  dst.setMunitionEndPoint(src.getMunitionEndPoint());
  dst.setMunitionEntityID(src.getMunitionEntityID());
  dst.setMunitionQuantity(src.getMunitionQuantity());
  dst.setMunitionSiteID(src.getMunitionSiteID());
  dst.setMunitionStartPoint(src.getMunitionStartPoint());
  dst.setNetworkMode(src.getNetworkMode());
  dst.setPort(src.getPort());
  dst.setReadIntervalUnchecked(src.getReadInterval());
  dst.setRotation(src.getRotation());
  dst.setRtpHeaderExpected(src.getRtpHeaderExpected());
  dst.setScale(src.getScale());
  dst.setScaleOrientation(src.getScaleOrientation());
  dst.setSiteID(src.getSiteID());
  dst.emitTimestamp(src.getTimestamp());
  dst.setTranslation(src.getTranslation());
  dst.X3DGroupingNode::setVisible(src.X3DGroupingNode::getVisible());
  dst.setWarhead(src.getWarhead());
  dst.setWriteIntervalUnchecked(src.getWriteInterval());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneEspduTransform(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(EspduTransform))
    return nullptr;
  auto dst = std::make_shared<EspduTransform>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const EspduTransform>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
