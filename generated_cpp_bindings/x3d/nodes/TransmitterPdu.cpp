#include "x3d/nodes/TransmitterPdu.hpp"

#include "x3d/nodes/X3DNodeFactory.hpp"

namespace x3d::nodes {
using namespace x3d::core;

std::string TransmitterPdu::nodeTypeName() const { return "TransmitterPdu"; }

std::string TransmitterPdu::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion TransmitterPdu::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &TransmitterPdu::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "address", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransmitterPdu>(n).getAddress());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setAddress(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getAddress(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "antennaLocation", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TransmitterPdu>(n).getAntennaLocation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setAntennaLocation(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getAntennaLocation(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "antennaPatternLength", X3DFieldType::SFInt32, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TransmitterPdu>(n).getAntennaPatternLength());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setAntennaPatternLength(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getAntennaPatternLength(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "antennaPatternType", X3DFieldType::SFInt32, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TransmitterPdu>(n).getAntennaPatternType());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setAntennaPatternType(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getAntennaPatternType(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "applicationID", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransmitterPdu>(n).getApplicationID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setApplicationID(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getApplicationID(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "bboxCenter", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransmitterPdu>(n)
                              .X3DBoundedObject::getBboxCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).X3DBoundedObject::setBboxCenterUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n)
                       .X3DBoundedObject::getBboxCenter(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "bboxDisplay", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransmitterPdu>(n)
                              .X3DBoundedObject::getBboxDisplay());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).X3DBoundedObject::setBboxDisplay(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n)
                       .X3DBoundedObject::getBboxDisplay(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bboxSize", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransmitterPdu>(n)
                              .X3DBoundedObject::getBboxSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).X3DBoundedObject::setBboxSizeUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n)
                       .X3DBoundedObject::getBboxSize(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "cryptoKeyID", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransmitterPdu>(n).getCryptoKeyID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setCryptoKeyID(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getCryptoKeyID(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "cryptoSystem", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransmitterPdu>(n).getCryptoSystem());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setCryptoSystem(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getCryptoSystem(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransmitterPdu>(n)
                              .X3DSensorNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).X3DSensorNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n)
                       .X3DSensorNode::getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TransmitterPdu>(n).X3DSensorNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).X3DSensorNode::setEnabled(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const TransmitterPdu>(n).X3DSensorNode::getEnabled(),
              &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "entityID", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransmitterPdu>(n).getEntityID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setEntityID(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getEntityID(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "frequency", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransmitterPdu>(n).getFrequency());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setFrequencyUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getFrequency(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "geoCoords", X3DFieldType::SFVec3d, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransmitterPdu>(n).getGeoCoords());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setGeoCoords(std::any_cast<SFVec3d>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getGeoCoords(),
                  &typeid(SFVec3d)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "geoSystem", X3DFieldType::MFString, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransmitterPdu>(n).getGeoSystem());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setGeoSystemUnchecked(
              std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getGeoSystem(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "inputSource", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransmitterPdu>(n).getInputSource());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setInputSource(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getInputSource(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransmitterPdu>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isActive", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TransmitterPdu>(n).X3DSensorNode::getIsActive());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).X3DSensorNode::emitIsActive(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const TransmitterPdu>(n).X3DSensorNode::getIsActive(),
              &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isNetworkReader", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TransmitterPdu>(n).getIsNetworkReader());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).emitIsNetworkReader(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getIsNetworkReader(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isNetworkWriter", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TransmitterPdu>(n).getIsNetworkWriter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).emitIsNetworkWriter(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getIsNetworkWriter(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isRtpHeaderHeard", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TransmitterPdu>(n).getIsRtpHeaderHeard());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).emitIsRtpHeaderHeard(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getIsRtpHeaderHeard(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isStandAlone", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransmitterPdu>(n).getIsStandAlone());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).emitIsStandAlone(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getIsStandAlone(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(
        FieldInfo{"lengthOfModulationParameters", X3DFieldType::SFInt32,
                  AccessType::InputOutput, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const TransmitterPdu>(n)
                                        .getLengthOfModulationParameters());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<TransmitterPdu>(n).setLengthOfModulationParameters(
                        std::any_cast<SFInt32>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const TransmitterPdu>(n)
                                 .getLengthOfModulationParameters(),
                            &typeid(SFInt32)};
                  },

                  X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TransmitterPdu>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "modulationTypeDetail", X3DFieldType::SFInt32, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TransmitterPdu>(n).getModulationTypeDetail());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setModulationTypeDetail(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getModulationTypeDetail(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "modulationTypeMajor", X3DFieldType::SFInt32, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TransmitterPdu>(n).getModulationTypeMajor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setModulationTypeMajor(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getModulationTypeMajor(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(
        FieldInfo{"modulationTypeSpreadSpectrum", X3DFieldType::SFInt32,
                  AccessType::InputOutput, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const TransmitterPdu>(n)
                                        .getModulationTypeSpreadSpectrum());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<TransmitterPdu>(n).setModulationTypeSpreadSpectrum(
                        std::any_cast<SFInt32>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const TransmitterPdu>(n)
                                 .getModulationTypeSpreadSpectrum(),
                            &typeid(SFInt32)};
                  },

                  X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "modulationTypeSystem", X3DFieldType::SFInt32, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TransmitterPdu>(n).getModulationTypeSystem());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setModulationTypeSystem(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getModulationTypeSystem(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "multicastRelayHost", X3DFieldType::SFString, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TransmitterPdu>(n).getMulticastRelayHost());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setMulticastRelayHost(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getMulticastRelayHost(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "multicastRelayPort", X3DFieldType::SFInt32, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TransmitterPdu>(n).getMulticastRelayPort());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setMulticastRelayPort(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getMulticastRelayPort(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "networkMode", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransmitterPdu>(n).getNetworkMode());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setNetworkMode(
              std::any_cast<NetworkModeChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(nodeCast<const TransmitterPdu>(n).getNetworkMode());
        },

        [](X3DNode &n, const std::string &s) {
          NetworkModeChoices ev;
          if (from_string(s, ev))
            nodeCast<TransmitterPdu>(n).setNetworkMode(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getNetworkMode(),
                  &typeid(NetworkModeChoices)};
        },

        X3DVersion{3, 0},
        std::span<const char *const>(EnumTokens<NetworkModeChoices>::values)});

    t.push_back(FieldInfo{
        "port", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransmitterPdu>(n).getPort());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setPort(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getPort(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "power", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransmitterPdu>(n).getPower());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setPower(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getPower(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "radioEntityTypeCategory", X3DFieldType::SFInt32,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TransmitterPdu>(n).getRadioEntityTypeCategory());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setRadioEntityTypeCategory(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const TransmitterPdu>(n).getRadioEntityTypeCategory(),
              &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "radioEntityTypeCountry", X3DFieldType::SFInt32,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TransmitterPdu>(n).getRadioEntityTypeCountry());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setRadioEntityTypeCountry(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const TransmitterPdu>(n).getRadioEntityTypeCountry(),
              &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "radioEntityTypeDomain", X3DFieldType::SFInt32, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TransmitterPdu>(n).getRadioEntityTypeDomain());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setRadioEntityTypeDomain(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getRadioEntityTypeDomain(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "radioEntityTypeKind", X3DFieldType::SFInt32, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TransmitterPdu>(n).getRadioEntityTypeKind());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setRadioEntityTypeKind(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getRadioEntityTypeKind(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(
        FieldInfo{"radioEntityTypeNomenclature", X3DFieldType::SFInt32,
                  AccessType::InputOutput, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const TransmitterPdu>(n)
                                        .getRadioEntityTypeNomenclature());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<TransmitterPdu>(n).setRadioEntityTypeNomenclature(
                        std::any_cast<SFInt32>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const TransmitterPdu>(n)
                                 .getRadioEntityTypeNomenclature(),
                            &typeid(SFInt32)};
                  },

                  X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "radioEntityTypeNomenclatureVersion", X3DFieldType::SFInt32,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransmitterPdu>(n)
                              .getRadioEntityTypeNomenclatureVersion());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setRadioEntityTypeNomenclatureVersion(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n)
                       .getRadioEntityTypeNomenclatureVersion(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "radioID", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransmitterPdu>(n).getRadioID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setRadioID(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getRadioID(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "readInterval", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransmitterPdu>(n).getReadInterval());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setReadIntervalUnchecked(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getReadInterval(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "relativeAntennaLocation", X3DFieldType::SFVec3f,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TransmitterPdu>(n).getRelativeAntennaLocation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setRelativeAntennaLocation(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const TransmitterPdu>(n).getRelativeAntennaLocation(),
              &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "rtpHeaderExpected", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TransmitterPdu>(n).getRtpHeaderExpected());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setRtpHeaderExpected(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getRtpHeaderExpected(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "siteID", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransmitterPdu>(n).getSiteID());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setSiteID(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getSiteID(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "timestamp", X3DFieldType::SFTime, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransmitterPdu>(n).getTimestamp());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).emitTimestamp(std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getTimestamp(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 0}});

    t.push_back(
        FieldInfo{"transmitFrequencyBandwidth", X3DFieldType::SFFloat,
                  AccessType::InputOutput, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const TransmitterPdu>(n)
                                        .getTransmitFrequencyBandwidth());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<TransmitterPdu>(n).setTransmitFrequencyBandwidth(
                        std::any_cast<SFFloat>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const TransmitterPdu>(n)
                                 .getTransmitFrequencyBandwidth(),
                            &typeid(SFFloat)};
                  },

                  X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "transmitState", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransmitterPdu>(n).getTransmitState());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setTransmitState(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getTransmitState(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "visible", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TransmitterPdu>(n).X3DBoundedObject::getVisible());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).X3DBoundedObject::setVisible(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const TransmitterPdu>(n).X3DBoundedObject::getVisible(),
              &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "whichGeometry", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransmitterPdu>(n).getWhichGeometry());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setWhichGeometry(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getWhichGeometry(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "writeInterval", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransmitterPdu>(n).getWriteInterval());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).setWriteIntervalUnchecked(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).getWriteInterval(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransmitterPdu>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransmitterPdu>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TransmitterPdu>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransmitterPdu>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TransmitterPdu>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransmitterPdu>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransmitterPdu>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void TransmitterPdu::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void TransmitterPdu::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesFrequency(getFrequency(), nodeTypeName(), getDEF(), out);

  checkRangesReadInterval(getReadInterval(), nodeTypeName(), getDEF(), out);

  checkRangesWriteInterval(getWriteInterval(), nodeTypeName(), getDEF(), out);
}

void TransmitterPdu::checkRangesFrequency(const SFInt32 &value,
                                          const std::string &nodeType,
                                          const std::string &defName,
                                          std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{nodeType, defName, "frequency",
                                  "frequency below minimum of 0"});
}

void TransmitterPdu::checkRangesReadInterval(
    const SFTime &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{nodeType, defName, "readInterval",
                                  "readInterval below minimum of 0"});
}

void TransmitterPdu::checkRangesWriteInterval(
    const SFTime &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{nodeType, defName, "writeInterval",
                                  "writeInterval below minimum of 0"});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createTransmitterPdu() {
  return std::make_shared<TransmitterPdu>();
}

static void cloneFields(const TransmitterPdu &src, TransmitterPdu &dst,
                        Remap &remap) {
  dst.setAddress(src.getAddress());
  dst.setAntennaLocation(src.getAntennaLocation());
  dst.setAntennaPatternLength(src.getAntennaPatternLength());
  dst.setAntennaPatternType(src.getAntennaPatternType());
  dst.setApplicationID(src.getApplicationID());
  dst.X3DBoundedObject::setBboxCenterUnchecked(
      src.X3DBoundedObject::getBboxCenter());
  dst.X3DBoundedObject::setBboxDisplay(src.X3DBoundedObject::getBboxDisplay());
  dst.X3DBoundedObject::setBboxSizeUnchecked(
      src.X3DBoundedObject::getBboxSize());
  dst.setCryptoKeyID(src.getCryptoKeyID());
  dst.setCryptoSystem(src.getCryptoSystem());
  dst.X3DSensorNode::setDescription(src.X3DSensorNode::getDescription());
  dst.X3DSensorNode::setEnabled(src.X3DSensorNode::getEnabled());
  dst.setEntityID(src.getEntityID());
  dst.setFrequencyUnchecked(src.getFrequency());
  dst.setGeoCoords(src.getGeoCoords());
  dst.setGeoSystemUnchecked(src.getGeoSystem());
  dst.setInputSource(src.getInputSource());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DSensorNode::emitIsActive(src.X3DSensorNode::getIsActive());
  dst.emitIsNetworkReader(src.getIsNetworkReader());
  dst.emitIsNetworkWriter(src.getIsNetworkWriter());
  dst.emitIsRtpHeaderHeard(src.getIsRtpHeaderHeard());
  dst.emitIsStandAlone(src.getIsStandAlone());
  dst.setLengthOfModulationParameters(src.getLengthOfModulationParameters());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setModulationTypeDetail(src.getModulationTypeDetail());
  dst.setModulationTypeMajor(src.getModulationTypeMajor());
  dst.setModulationTypeSpreadSpectrum(src.getModulationTypeSpreadSpectrum());
  dst.setModulationTypeSystem(src.getModulationTypeSystem());
  dst.setMulticastRelayHost(src.getMulticastRelayHost());
  dst.setMulticastRelayPort(src.getMulticastRelayPort());
  dst.setNetworkMode(src.getNetworkMode());
  dst.setPort(src.getPort());
  dst.setPower(src.getPower());
  dst.setRadioEntityTypeCategory(src.getRadioEntityTypeCategory());
  dst.setRadioEntityTypeCountry(src.getRadioEntityTypeCountry());
  dst.setRadioEntityTypeDomain(src.getRadioEntityTypeDomain());
  dst.setRadioEntityTypeKind(src.getRadioEntityTypeKind());
  dst.setRadioEntityTypeNomenclature(src.getRadioEntityTypeNomenclature());
  dst.setRadioEntityTypeNomenclatureVersion(
      src.getRadioEntityTypeNomenclatureVersion());
  dst.setRadioID(src.getRadioID());
  dst.setReadIntervalUnchecked(src.getReadInterval());
  dst.setRelativeAntennaLocation(src.getRelativeAntennaLocation());
  dst.setRtpHeaderExpected(src.getRtpHeaderExpected());
  dst.setSiteID(src.getSiteID());
  dst.emitTimestamp(src.getTimestamp());
  dst.setTransmitFrequencyBandwidth(src.getTransmitFrequencyBandwidth());
  dst.setTransmitState(src.getTransmitState());
  dst.X3DBoundedObject::setVisible(src.X3DBoundedObject::getVisible());
  dst.setWhichGeometry(src.getWhichGeometry());
  dst.setWriteIntervalUnchecked(src.getWriteInterval());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneTransmitterPdu(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(TransmitterPdu))
    return nullptr;
  auto dst = std::make_shared<TransmitterPdu>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const TransmitterPdu>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
