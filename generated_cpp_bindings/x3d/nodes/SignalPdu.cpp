#include "x3d/nodes/SignalPdu.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

SignalPdu::SignalPdu()
    : _address{getDefaultAddress()}, _applicationID{getDefaultApplicationID()},
      _data{}, _dataLength{getDefaultDataLength()},
      _encodingScheme{getDefaultEncodingScheme()},
      _entityID{getDefaultEntityID()}, _geoCoords{getDefaultGeoCoords()},
      _geoSystem{getDefaultGeoSystem()}, _isNetworkReader{}, _isNetworkWriter{},
      _isRtpHeaderHeard{}, _isStandAlone{}, _multicastRelayHost{},
      _multicastRelayPort{getDefaultMulticastRelayPort()},
      _port{getDefaultPort()}, _radioID{getDefaultRadioID()},
      _readInterval{getDefaultReadInterval()},
      _rtpHeaderExpected{getDefaultRtpHeaderExpected()},
      _sampleRate{getDefaultSampleRate()}, _samples{getDefaultSamples()},
      _siteID{getDefaultSiteID()}, _tdlType{getDefaultTdlType()},
      _timestamp{-1.0}, _whichGeometry{getDefaultWhichGeometry()},
      _writeInterval{getDefaultWriteInterval()} {}

SignalPdu::~SignalPdu() = default;

std::string SignalPdu::getContainerFieldType() { return "xs:NMTOKEN"; }

SFString SignalPdu::getDefaultAddress() { return "localhost"; }

void SignalPdu::setAddress(const SFString &value) { _address = value; }

void SignalPdu::setAddress(SFString &&value) { _address = std::move(value); }

SFInt32 SignalPdu::getDefaultApplicationID() { return 0; }

void SignalPdu::setData(const MFInt32 &value) { _data = value; }

void SignalPdu::setData(MFInt32 &&value) { _data = std::move(value); }

SFInt32 SignalPdu::getDefaultDataLength() { return 0; }

SFInt32 SignalPdu::getDefaultEncodingScheme() { return 0; }

SFInt32 SignalPdu::getDefaultEntityID() { return 0; }

SFVec3d SignalPdu::getDefaultGeoCoords() { return SFVec3d{0, 0, 0}; }

MFString SignalPdu::getDefaultGeoSystem() {
  return std::vector<std::string>{"GD", "WE"};
}

void SignalPdu::setGeoSystemUnchecked(const MFString &value) {
  _geoSystem = value;
}

void SignalPdu::setMulticastRelayHost(const SFString &value) {
  _multicastRelayHost = value;
}

void SignalPdu::setMulticastRelayHost(SFString &&value) {
  _multicastRelayHost = std::move(value);
}

SFInt32 SignalPdu::getDefaultMulticastRelayPort() { return 0; }

NetworkModeChoices SignalPdu::getDefaultNetworkMode() {
  return NetworkModeChoices::STANDALONE;
}

SFInt32 SignalPdu::getDefaultPort() { return 0; }

SFInt32 SignalPdu::getDefaultRadioID() { return 0; }

SFTime SignalPdu::getDefaultReadInterval() { return 0.1; }

void SignalPdu::validateReadInterval(const SFTime &value) {
  if (value < 0)
    throw std::out_of_range("readInterval must be at least 0");
}

void SignalPdu::setReadInterval(const SFTime &value) {
  validateReadInterval(value);
  setReadIntervalUnchecked(value);
}

void SignalPdu::setReadIntervalUnchecked(const SFTime &value) {
  _readInterval = value;
}

void SignalPdu::setReadInterval(SFTime &&value) {
  validateReadInterval(value);
  _readInterval = std::move(value);
}

SFBool SignalPdu::getDefaultRtpHeaderExpected() { return false; }

SFInt32 SignalPdu::getDefaultSampleRate() { return 0; }

SFInt32 SignalPdu::getDefaultSamples() { return 0; }

SFInt32 SignalPdu::getDefaultSiteID() { return 0; }

SFInt32 SignalPdu::getDefaultTdlType() { return 0; }

SFInt32 SignalPdu::getDefaultWhichGeometry() { return 1; }

SFTime SignalPdu::getDefaultWriteInterval() { return 1.0; }

void SignalPdu::validateWriteInterval(const SFTime &value) {
  if (value < 0)
    throw std::out_of_range("writeInterval must be at least 0");
}

void SignalPdu::setWriteInterval(const SFTime &value) {
  validateWriteInterval(value);
  setWriteIntervalUnchecked(value);
}

void SignalPdu::setWriteIntervalUnchecked(const SFTime &value) {
  _writeInterval = value;
}

void SignalPdu::setWriteInterval(SFTime &&value) {
  validateWriteInterval(value);
  _writeInterval = std::move(value);
}

std::string SignalPdu::nodeTypeName() const { return "SignalPdu"; }

std::string SignalPdu::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion SignalPdu::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &SignalPdu::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "address", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).getAddress());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).setAddress(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).getAddress(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "applicationID", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).getApplicationID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).setApplicationID(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).getApplicationID(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "bboxCenter", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SignalPdu>(n).X3DBoundedObject::getBboxCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).X3DBoundedObject::setBboxCenterUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const SignalPdu>(n).X3DBoundedObject::getBboxCenter(),
              &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "bboxDisplay", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SignalPdu>(n).X3DBoundedObject::getBboxDisplay());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).X3DBoundedObject::setBboxDisplay(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const SignalPdu>(n).X3DBoundedObject::getBboxDisplay(),
              &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bboxSize", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SignalPdu>(n).X3DBoundedObject::getBboxSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).X3DBoundedObject::setBboxSizeUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).X3DBoundedObject::getBboxSize(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "data", X3DFieldType::MFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).getData());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).setData(std::any_cast<MFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).getData(), &typeid(MFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "dataLength", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).getDataLength());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).setDataLength(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).getDataLength(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SignalPdu>(n).X3DSensorNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).X3DSensorNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).X3DSensorNode::getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SignalPdu>(n).X3DSensorNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).X3DSensorNode::setEnabled(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).X3DSensorNode::getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "encodingScheme", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).getEncodingScheme());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).setEncodingScheme(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).getEncodingScheme(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "entityID", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).getEntityID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).setEntityID(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).getEntityID(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "geoCoords", X3DFieldType::SFVec3d, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).getGeoCoords());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).setGeoCoords(std::any_cast<SFVec3d>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).getGeoCoords(),
                  &typeid(SFVec3d)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "geoSystem", X3DFieldType::MFString, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).getGeoSystem());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).setGeoSystemUnchecked(
              std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).getGeoSystem(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isActive", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SignalPdu>(n).X3DSensorNode::getIsActive());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).X3DSensorNode::emitIsActive(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).X3DSensorNode::getIsActive(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isNetworkReader", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).getIsNetworkReader());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).emitIsNetworkReader(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).getIsNetworkReader(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isNetworkWriter", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).getIsNetworkWriter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).emitIsNetworkWriter(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).getIsNetworkWriter(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isRtpHeaderHeard", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).getIsRtpHeaderHeard());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).emitIsRtpHeaderHeard(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).getIsRtpHeaderHeard(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isStandAlone", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).getIsStandAlone());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).emitIsStandAlone(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).getIsStandAlone(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).X3DNode::setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "multicastRelayHost", X3DFieldType::SFString, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).getMulticastRelayHost());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).setMulticastRelayHost(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).getMulticastRelayHost(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "multicastRelayPort", X3DFieldType::SFInt32, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).getMulticastRelayPort());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).setMulticastRelayPort(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).getMulticastRelayPort(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "networkMode", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).getNetworkMode());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).setNetworkMode(
              std::any_cast<NetworkModeChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(nodeCast<const SignalPdu>(n).getNetworkMode());
        },

        [](X3DNode &n, const std::string &s) {
          NetworkModeChoices ev;
          if (from_string(s, ev))
            nodeCast<SignalPdu>(n).setNetworkMode(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).getNetworkMode(),
                  &typeid(NetworkModeChoices)};
        },

        X3DVersion{3, 0},
        std::span<const char *const>(EnumTokens<NetworkModeChoices>::values)});

    t.push_back(FieldInfo{
        "port", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).getPort());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).setPort(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).getPort(), &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "radioID", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).getRadioID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).setRadioID(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).getRadioID(), &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "readInterval", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).getReadInterval());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).setReadIntervalUnchecked(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).getReadInterval(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "rtpHeaderExpected", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).getRtpHeaderExpected());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).setRtpHeaderExpected(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).getRtpHeaderExpected(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "sampleRate", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).getSampleRate());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).setSampleRate(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).getSampleRate(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "samples", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).getSamples());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).setSamples(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).getSamples(), &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "siteID", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).getSiteID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).setSiteID(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).getSiteID(), &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "tdlType", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).getTdlType());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).setTdlType(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).getTdlType(), &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "timestamp", X3DFieldType::SFTime, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).getTimestamp());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).emitTimestamp(std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).getTimestamp(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "visible", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SignalPdu>(n).X3DBoundedObject::getVisible());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).X3DBoundedObject::setVisible(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).X3DBoundedObject::getVisible(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "whichGeometry", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).getWhichGeometry());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).setWhichGeometry(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).getWhichGeometry(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "writeInterval", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).getWriteInterval());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).setWriteIntervalUnchecked(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).getWriteInterval(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).X3DNode::setClass_(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SignalPdu>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SignalPdu>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SignalPdu>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void SignalPdu::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void SignalPdu::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesReadInterval(getReadInterval(), nodeTypeName(), getDEF(), out);

  checkRangesWriteInterval(getWriteInterval(), nodeTypeName(), getDEF(), out);
}

void SignalPdu::checkRangesReadInterval(const SFTime &value,
                                        const std::string &nodeType,
                                        const std::string &defName,
                                        std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "readInterval",
        x3d::core::rangeDetail("readInterval", value, "must be at least 0")});
}

void SignalPdu::checkRangesWriteInterval(const SFTime &value,
                                         const std::string &nodeType,
                                         const std::string &defName,
                                         std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "writeInterval",
        x3d::core::rangeDetail("writeInterval", value, "must be at least 0")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createSignalPdu() {
  return std::make_shared<SignalPdu>();
}

static void cloneFields(const SignalPdu &src, SignalPdu &dst, Remap &remap) {
  dst.setAddress(src.getAddress());
  dst.setApplicationID(src.getApplicationID());
  dst.X3DBoundedObject::setBboxCenterUnchecked(
      src.X3DBoundedObject::getBboxCenter());
  dst.X3DBoundedObject::setBboxDisplay(src.X3DBoundedObject::getBboxDisplay());
  dst.X3DBoundedObject::setBboxSizeUnchecked(
      src.X3DBoundedObject::getBboxSize());
  dst.shareData(src);
  dst.setDataLength(src.getDataLength());
  dst.X3DSensorNode::setDescription(src.X3DSensorNode::getDescription());
  dst.X3DSensorNode::setEnabled(src.X3DSensorNode::getEnabled());
  dst.setEncodingScheme(src.getEncodingScheme());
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
  dst.setRtpHeaderExpected(src.getRtpHeaderExpected());
  dst.setSampleRate(src.getSampleRate());
  dst.setSamples(src.getSamples());
  dst.setSiteID(src.getSiteID());
  dst.setTdlType(src.getTdlType());
  dst.emitTimestamp(src.getTimestamp());
  dst.X3DBoundedObject::setVisible(src.X3DBoundedObject::getVisible());
  dst.setWhichGeometry(src.getWhichGeometry());
  dst.setWriteIntervalUnchecked(src.getWriteInterval());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneSignalPdu(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(SignalPdu))
    return nullptr;
  auto dst = std::make_shared<SignalPdu>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const SignalPdu>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
