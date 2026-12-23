#include "x3d/nodes/ReceiverPdu.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

ReceiverPdu::ReceiverPdu()
    : _address{getDefaultAddress()}, _applicationID{getDefaultApplicationID()},
      _entityID{getDefaultEntityID()}, _geoCoords{getDefaultGeoCoords()},
      _geoSystem{getDefaultGeoSystem()}, _isNetworkReader{}, _isNetworkWriter{},
      _isRtpHeaderHeard{}, _isStandAlone{}, _multicastRelayHost{},
      _multicastRelayPort{getDefaultMulticastRelayPort()},
      _port{getDefaultPort()}, _radioID{getDefaultRadioID()},
      _readInterval{getDefaultReadInterval()},
      _receivedPower{getDefaultReceivedPower()},
      _receiverState{getDefaultReceiverState()},
      _rtpHeaderExpected{getDefaultRtpHeaderExpected()},
      _siteID{getDefaultSiteID()}, _timestamp{-1.0},
      _transmitterApplicationID{getDefaultTransmitterApplicationID()},
      _transmitterEntityID{getDefaultTransmitterEntityID()},
      _transmitterRadioID{getDefaultTransmitterRadioID()},
      _transmitterSiteID{getDefaultTransmitterSiteID()},
      _whichGeometry{getDefaultWhichGeometry()},
      _writeInterval{getDefaultWriteInterval()} {}

ReceiverPdu::~ReceiverPdu() = default;

std::string ReceiverPdu::getContainerFieldType() { return "xs:NMTOKEN"; }

SFString ReceiverPdu::getDefaultAddress() { return "localhost"; }

void ReceiverPdu::setAddress(const SFString &value) { _address = value; }

void ReceiverPdu::setAddress(SFString &&value) { _address = std::move(value); }

SFInt32 ReceiverPdu::getDefaultApplicationID() { return 0; }

SFInt32 ReceiverPdu::getDefaultEntityID() { return 0; }

SFVec3d ReceiverPdu::getDefaultGeoCoords() { return SFVec3d{0, 0, 0}; }

MFString ReceiverPdu::getDefaultGeoSystem() {
  return std::vector<std::string>{"GD", "WE"};
}

void ReceiverPdu::setGeoSystemUnchecked(const MFString &value) {
  _geoSystem = value;
}

void ReceiverPdu::setMulticastRelayHost(const SFString &value) {
  _multicastRelayHost = value;
}

void ReceiverPdu::setMulticastRelayHost(SFString &&value) {
  _multicastRelayHost = std::move(value);
}

SFInt32 ReceiverPdu::getDefaultMulticastRelayPort() { return 0; }

NetworkModeChoices ReceiverPdu::getDefaultNetworkMode() {
  return NetworkModeChoices::STANDALONE;
}

SFInt32 ReceiverPdu::getDefaultPort() { return 0; }

SFInt32 ReceiverPdu::getDefaultRadioID() { return 0; }

SFTime ReceiverPdu::getDefaultReadInterval() { return 0.1; }

void ReceiverPdu::validateReadInterval(const SFTime &value) {
  if (value < 0)
    throw std::out_of_range("readInterval must be at least 0");
}

void ReceiverPdu::setReadInterval(const SFTime &value) {
  validateReadInterval(value);
  setReadIntervalUnchecked(value);
}

void ReceiverPdu::setReadIntervalUnchecked(const SFTime &value) {
  _readInterval = value;
}

void ReceiverPdu::setReadInterval(SFTime &&value) {
  validateReadInterval(value);
  _readInterval = std::move(value);
}

SFFloat ReceiverPdu::getDefaultReceivedPower() { return 0.0f; }

SFInt32 ReceiverPdu::getDefaultReceiverState() { return 0; }

SFBool ReceiverPdu::getDefaultRtpHeaderExpected() { return false; }

SFInt32 ReceiverPdu::getDefaultSiteID() { return 0; }

SFInt32 ReceiverPdu::getDefaultTransmitterApplicationID() { return 0; }

SFInt32 ReceiverPdu::getDefaultTransmitterEntityID() { return 0; }

SFInt32 ReceiverPdu::getDefaultTransmitterRadioID() { return 0; }

SFInt32 ReceiverPdu::getDefaultTransmitterSiteID() { return 0; }

SFInt32 ReceiverPdu::getDefaultWhichGeometry() { return 1; }

SFTime ReceiverPdu::getDefaultWriteInterval() { return 1.0; }

void ReceiverPdu::validateWriteInterval(const SFTime &value) {
  if (value < 0)
    throw std::out_of_range("writeInterval must be at least 0");
}

void ReceiverPdu::setWriteInterval(const SFTime &value) {
  validateWriteInterval(value);
  setWriteIntervalUnchecked(value);
}

void ReceiverPdu::setWriteIntervalUnchecked(const SFTime &value) {
  _writeInterval = value;
}

void ReceiverPdu::setWriteInterval(SFTime &&value) {
  validateWriteInterval(value);
  _writeInterval = std::move(value);
}

std::string ReceiverPdu::nodeTypeName() const { return "ReceiverPdu"; }

std::string ReceiverPdu::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion ReceiverPdu::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &ReceiverPdu::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "address", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ReceiverPdu>(n).getAddress());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).setAddress(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).getAddress(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "applicationID", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ReceiverPdu>(n).getApplicationID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).setApplicationID(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).getApplicationID(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "bboxCenter", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ReceiverPdu>(n).X3DBoundedObject::getBboxCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).X3DBoundedObject::setBboxCenterUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ReceiverPdu>(n).X3DBoundedObject::getBboxCenter(),
              &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "bboxDisplay", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ReceiverPdu>(n)
                              .X3DBoundedObject::getBboxDisplay());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).X3DBoundedObject::setBboxDisplay(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n)
                       .X3DBoundedObject::getBboxDisplay(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bboxSize", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ReceiverPdu>(n).X3DBoundedObject::getBboxSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).X3DBoundedObject::setBboxSizeUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ReceiverPdu>(n).X3DBoundedObject::getBboxSize(),
              &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ReceiverPdu>(n).X3DSensorNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).X3DSensorNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ReceiverPdu>(n).X3DSensorNode::getDescription(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ReceiverPdu>(n).X3DSensorNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).X3DSensorNode::setEnabled(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).X3DSensorNode::getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "entityID", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ReceiverPdu>(n).getEntityID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).setEntityID(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).getEntityID(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "geoCoords", X3DFieldType::SFVec3d, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ReceiverPdu>(n).getGeoCoords());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).setGeoCoords(std::any_cast<SFVec3d>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).getGeoCoords(),
                  &typeid(SFVec3d)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "geoSystem", X3DFieldType::MFString, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ReceiverPdu>(n).getGeoSystem());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).setGeoSystemUnchecked(
              std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).getGeoSystem(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ReceiverPdu>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isActive", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ReceiverPdu>(n).X3DSensorNode::getIsActive());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).X3DSensorNode::emitIsActive(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).X3DSensorNode::getIsActive(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isNetworkReader", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ReceiverPdu>(n).getIsNetworkReader());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).emitIsNetworkReader(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).getIsNetworkReader(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isNetworkWriter", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ReceiverPdu>(n).getIsNetworkWriter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).emitIsNetworkWriter(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).getIsNetworkWriter(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isRtpHeaderHeard", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ReceiverPdu>(n).getIsRtpHeaderHeard());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).emitIsRtpHeaderHeard(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).getIsRtpHeaderHeard(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isStandAlone", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ReceiverPdu>(n).getIsStandAlone());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).emitIsStandAlone(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).getIsStandAlone(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ReceiverPdu>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "multicastRelayHost", X3DFieldType::SFString, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ReceiverPdu>(n).getMulticastRelayHost());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).setMulticastRelayHost(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).getMulticastRelayHost(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "multicastRelayPort", X3DFieldType::SFInt32, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ReceiverPdu>(n).getMulticastRelayPort());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).setMulticastRelayPort(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).getMulticastRelayPort(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "networkMode", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ReceiverPdu>(n).getNetworkMode());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).setNetworkMode(
              std::any_cast<NetworkModeChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(nodeCast<const ReceiverPdu>(n).getNetworkMode());
        },

        [](X3DNode &n, const std::string &s) {
          NetworkModeChoices ev;
          if (from_string(s, ev))
            nodeCast<ReceiverPdu>(n).setNetworkMode(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).getNetworkMode(),
                  &typeid(NetworkModeChoices)};
        },

        X3DVersion{3, 0},
        std::span<const char *const>(EnumTokens<NetworkModeChoices>::values)});

    t.push_back(FieldInfo{
        "port", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ReceiverPdu>(n).getPort());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).setPort(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).getPort(), &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "radioID", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ReceiverPdu>(n).getRadioID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).setRadioID(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).getRadioID(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "readInterval", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ReceiverPdu>(n).getReadInterval());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).setReadIntervalUnchecked(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).getReadInterval(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "receivedPower", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ReceiverPdu>(n).getReceivedPower());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).setReceivedPower(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).getReceivedPower(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "receiverState", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ReceiverPdu>(n).getReceiverState());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).setReceiverState(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).getReceiverState(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "rtpHeaderExpected", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ReceiverPdu>(n).getRtpHeaderExpected());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).setRtpHeaderExpected(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).getRtpHeaderExpected(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "siteID", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ReceiverPdu>(n).getSiteID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).setSiteID(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).getSiteID(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "timestamp", X3DFieldType::SFTime, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ReceiverPdu>(n).getTimestamp());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).emitTimestamp(std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).getTimestamp(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "transmitterApplicationID", X3DFieldType::SFInt32,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ReceiverPdu>(n).getTransmitterApplicationID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).setTransmitterApplicationID(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).getTransmitterApplicationID(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "transmitterEntityID", X3DFieldType::SFInt32, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ReceiverPdu>(n).getTransmitterEntityID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).setTransmitterEntityID(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).getTransmitterEntityID(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "transmitterRadioID", X3DFieldType::SFInt32, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ReceiverPdu>(n).getTransmitterRadioID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).setTransmitterRadioID(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).getTransmitterRadioID(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "transmitterSiteID", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ReceiverPdu>(n).getTransmitterSiteID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).setTransmitterSiteID(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).getTransmitterSiteID(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "visible", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ReceiverPdu>(n).X3DBoundedObject::getVisible());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).X3DBoundedObject::setVisible(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ReceiverPdu>(n).X3DBoundedObject::getVisible(),
              &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "whichGeometry", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ReceiverPdu>(n).getWhichGeometry());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).setWhichGeometry(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).getWhichGeometry(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "writeInterval", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ReceiverPdu>(n).getWriteInterval());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).setWriteIntervalUnchecked(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).getWriteInterval(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ReceiverPdu>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ReceiverPdu>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ReceiverPdu>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ReceiverPdu>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ReceiverPdu>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ReceiverPdu>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ReceiverPdu>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void ReceiverPdu::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void ReceiverPdu::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesReadInterval(getReadInterval(), nodeTypeName(), getDEF(), out);

  checkRangesWriteInterval(getWriteInterval(), nodeTypeName(), getDEF(), out);
}

void ReceiverPdu::checkRangesReadInterval(const SFTime &value,
                                          const std::string &nodeType,
                                          const std::string &defName,
                                          std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "readInterval",
        x3d::core::rangeDetail("readInterval", value, "must be at least 0")});
}

void ReceiverPdu::checkRangesWriteInterval(const SFTime &value,
                                           const std::string &nodeType,
                                           const std::string &defName,
                                           std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "writeInterval",
        x3d::core::rangeDetail("writeInterval", value, "must be at least 0")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createReceiverPdu() {
  return std::make_shared<ReceiverPdu>();
}

static void cloneFields(const ReceiverPdu &src, ReceiverPdu &dst,
                        Remap &remap) {
  dst.setAddress(src.getAddress());
  dst.setApplicationID(src.getApplicationID());
  dst.X3DBoundedObject::setBboxCenterUnchecked(
      src.X3DBoundedObject::getBboxCenter());
  dst.X3DBoundedObject::setBboxDisplay(src.X3DBoundedObject::getBboxDisplay());
  dst.X3DBoundedObject::setBboxSizeUnchecked(
      src.X3DBoundedObject::getBboxSize());
  dst.X3DSensorNode::setDescription(src.X3DSensorNode::getDescription());
  dst.X3DSensorNode::setEnabled(src.X3DSensorNode::getEnabled());
  dst.setEntityID(src.getEntityID());
  dst.setGeoCoords(src.getGeoCoords());
  dst.shareGeoSystem(src);
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DSensorNode::emitIsActive(src.X3DSensorNode::getIsActive());
  dst.emitIsNetworkReader(src.getIsNetworkReader());
  dst.emitIsNetworkWriter(src.getIsNetworkWriter());
  dst.emitIsRtpHeaderHeard(src.getIsRtpHeaderHeard());
  dst.emitIsStandAlone(src.getIsStandAlone());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setMulticastRelayHost(src.getMulticastRelayHost());
  dst.setMulticastRelayPort(src.getMulticastRelayPort());
  dst.setNetworkMode(src.getNetworkMode());
  dst.setPort(src.getPort());
  dst.setRadioID(src.getRadioID());
  dst.setReadIntervalUnchecked(src.getReadInterval());
  dst.setReceivedPower(src.getReceivedPower());
  dst.setReceiverState(src.getReceiverState());
  dst.setRtpHeaderExpected(src.getRtpHeaderExpected());
  dst.setSiteID(src.getSiteID());
  dst.emitTimestamp(src.getTimestamp());
  dst.setTransmitterApplicationID(src.getTransmitterApplicationID());
  dst.setTransmitterEntityID(src.getTransmitterEntityID());
  dst.setTransmitterRadioID(src.getTransmitterRadioID());
  dst.setTransmitterSiteID(src.getTransmitterSiteID());
  dst.X3DBoundedObject::setVisible(src.X3DBoundedObject::getVisible());
  dst.setWhichGeometry(src.getWhichGeometry());
  dst.setWriteIntervalUnchecked(src.getWriteInterval());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneReceiverPdu(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(ReceiverPdu))
    return nullptr;
  auto dst = std::make_shared<ReceiverPdu>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const ReceiverPdu>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
