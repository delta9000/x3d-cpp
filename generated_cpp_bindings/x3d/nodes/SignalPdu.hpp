#pragma once

#include "x3d/core/X3Denums.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DBoundedObject.hpp"
#include "x3d/nodes/X3DNetworkSensorNode.hpp"
#include <string>
#include <utility>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFInt32;
using x3d::core::MFString;
using x3d::core::NetworkModeChoices;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFInt32;
using x3d::core::SFString;
using x3d::core::SFTime;
using x3d::core::SFVec3d;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class SignalPdu
 * @brief SignalPdu is a networked Protocol Data Unit (PDU) information node
 * that communicates the transmission of voice, audio or other data modeled in a
 * simulation.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/dis.html#SignalPdu
 */
class SignalPdu : public virtual X3DNetworkSensorNode,
                  public virtual X3DBoundedObject {
public:
  SignalPdu();

  ~SignalPdu();

  static SFString getDefaultAddress();

  static SFInt32 getDefaultApplicationID();

  static SFInt32 getDefaultDataLength();

  static SFInt32 getDefaultEncodingScheme();

  static SFInt32 getDefaultEntityID();

  static SFVec3d getDefaultGeoCoords();

  static MFString getDefaultGeoSystem();

  static SFInt32 getDefaultMulticastRelayPort();

  static NetworkModeChoices getDefaultNetworkMode();

  static SFInt32 getDefaultPort();

  static SFInt32 getDefaultRadioID();

  static SFTime getDefaultReadInterval();

  static SFBool getDefaultRtpHeaderExpected();

  static SFInt32 getDefaultSampleRate();

  static SFInt32 getDefaultSamples();

  static SFInt32 getDefaultSiteID();

  static SFInt32 getDefaultTdlType();

  static SFInt32 getDefaultWhichGeometry();

  static SFTime getDefaultWriteInterval();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "DIS"; }

  static int componentLevel() { return 1; }

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details Multicast network address, or else 'localhost'.
   */
  const SFString &getAddress() const { return _address; }

  /**
   * Access: inputOutput.
   * @details Multicast network address, or else 'localhost'.
   */
  void setAddress(const SFString &value);

  void setAddress(SFString &&value);

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details Each simulation application that can respond to simulation
   * management PDUs needs to have a unique applicationID.
   */
  const SFInt32 &getApplicationID() const { return _applicationID; }

  /**
   * Access: inputOutput.
   * @details Each simulation application that can respond to simulation
   * management PDUs needs to have a unique applicationID.
   */
  void setApplicationID(const SFInt32 &value) { _applicationID = value; }

  /**
   * MFInt32; access: inputOutput. Borrows the stored value.
   * @details Holds audio or digital data conveyed by the radio transmission.
   */
  const MFInt32 &getData() const { return _data.get(); }

  /**
   * Access: inputOutput.
   * @details Holds audio or digital data conveyed by the radio transmission.
   */
  void setData(const MFInt32 &value);

  void setData(MFInt32 &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareData(const SignalPdu &source) { _data = source._data; }

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details number of bits of digital voice audio or digital data being sent
   * in the Signal PDU.
   */
  const SFInt32 &getDataLength() const { return _dataLength; }

  /**
   * Access: inputOutput.
   * @details number of bits of digital voice audio or digital data being sent
   * in the Signal PDU.
   */
  void setDataLength(const SFInt32 &value) { _dataLength = value; }

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details designates both Encoding Class and Encoding Type.
   */
  const SFInt32 &getEncodingScheme() const { return _encodingScheme; }

  /**
   * Access: inputOutput.
   * @details designates both Encoding Class and Encoding Type.
   */
  void setEncodingScheme(const SFInt32 &value) { _encodingScheme = value; }

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details EntityID unique ID for entity within that application.
   */
  const SFInt32 &getEntityID() const { return _entityID; }

  /**
   * Access: inputOutput.
   * @details EntityID unique ID for entity within that application.
   */
  void setEntityID(const SFInt32 &value) { _entityID = value; }

  /**
   * SFVec3d; access: inputOutput. Borrows the stored value.
   * @details Geographic location (specified in current geoSystem coordinates)
   * for children geometry (specified in relative coordinate system, in meters).
   */
  const SFVec3d &getGeoCoords() const { return _geoCoords; }

  /**
   * Access: inputOutput.
   * @details Geographic location (specified in current geoSystem coordinates)
   * for children geometry (specified in relative coordinate system, in meters).
   */
  void setGeoCoords(const SFVec3d &value) { _geoCoords = value; }

  void setGeoCoords(SFVec3d &&value) { _geoCoords = std::move(value); }

  /**
   * MFString; access: initializeOnly. Borrows the stored value.
   * @details Identifies spatial reference frame: Geodetic (GD), Geocentric
   * (GC), Universal Transverse Mercator (UTM).
   */
  const MFString &getGeoSystem() const { return _geoSystem.get(); }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setGeoSystemUnchecked(const MFString &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareGeoSystem(const SignalPdu &source) {
    _geoSystem = source._geoSystem;
  }

  /**
   * SFBool; access: outputOnly. Borrows the stored value.
   * @details Whether networkMode='remote' (listen to network as copy of remote
   * entity).
   */
  const SFBool &getIsNetworkReader() const { return _isNetworkReader; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details Whether networkMode='remote' (listen to network as copy of remote
   * entity).
   */
  void emitIsNetworkReader(const SFBool &value) { _isNetworkReader = value; }

  /**
   * SFBool; access: outputOnly. Borrows the stored value.
   * @details Whether networkMode='master' (output to network as master entity
   * at writeInterval).
   */
  const SFBool &getIsNetworkWriter() const { return _isNetworkWriter; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details Whether networkMode='master' (output to network as master entity
   * at writeInterval).
   */
  void emitIsNetworkWriter(const SFBool &value) { _isNetworkWriter = value; }

  /**
   * SFBool; access: outputOnly. Borrows the stored value.
   * @details Whether incoming DIS packets have an RTP header prepended.
   */
  const SFBool &getIsRtpHeaderHeard() const { return _isRtpHeaderHeard; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details Whether incoming DIS packets have an RTP header prepended.
   */
  void emitIsRtpHeaderHeard(const SFBool &value) { _isRtpHeaderHeard = value; }

  /**
   * SFBool; access: outputOnly. Borrows the stored value.
   * @details Whether networkMode='local' (ignore network but still respond to
   * local events).
   */
  const SFBool &getIsStandAlone() const { return _isStandAlone; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details Whether networkMode='local' (ignore network but still respond to
   * local events).
   */
  void emitIsStandAlone(const SFBool &value) { _isStandAlone = value; }

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details Fallback server address if multicast not available locally.
   */
  const SFString &getMulticastRelayHost() const { return _multicastRelayHost; }

  /**
   * Access: inputOutput.
   * @details Fallback server address if multicast not available locally.
   */
  void setMulticastRelayHost(const SFString &value);

  void setMulticastRelayHost(SFString &&value);

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details Fallback server port if multicast not available locally.
   */
  const SFInt32 &getMulticastRelayPort() const { return _multicastRelayPort; }

  /**
   * Access: inputOutput.
   * @details Fallback server port if multicast not available locally.
   */
  void setMulticastRelayPort(const SFInt32 &value) {
    _multicastRelayPort = value;
  }

  /**
   * NetworkModeChoices; access: inputOutput. Borrows the stored value.
   * @details Whether this entity is ignoring the network, sending DIS packets
   * to the network, or receiving DIS packets from the network.
   */
  const NetworkModeChoices &getNetworkMode() const { return _networkMode; }

  /**
   * Access: inputOutput.
   * @details Whether this entity is ignoring the network, sending DIS packets
   * to the network, or receiving DIS packets from the network.
   */
  void setNetworkMode(const NetworkModeChoices &value) { _networkMode = value; }

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details Multicast network port, for example: 3000.
   */
  const SFInt32 &getPort() const { return _port; }

  /**
   * Access: inputOutput.
   * @details Multicast network port, for example: 3000.
   */
  void setPort(const SFInt32 &value) { _port = value; }

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details Identifies a particular radio within a given entity.
   */
  const SFInt32 &getRadioID() const { return _radioID; }

  /**
   * Access: inputOutput.
   * @details Identifies a particular radio within a given entity.
   */
  void setRadioID(const SFInt32 &value) { _radioID = value; }

  /**
   * SFTime; access: inputOutput. Borrows the stored value.
   * @details Seconds between read updates, 0 means no reading.
   */
  const SFTime &getReadInterval() const { return _readInterval; }

  /**
   * Access: inputOutput.
   * @details Seconds between read updates, 0 means no reading.
   */
  void setReadInterval(const SFTime &value);

  void setReadInterval(SFTime &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setReadInterval() for range validation.
   */

  void setReadIntervalUnchecked(const SFTime &value);

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details Whether RTP headers are prepended to DIS PDUs.
   */
  const SFBool &getRtpHeaderExpected() const { return _rtpHeaderExpected; }

  /**
   * Access: inputOutput.
   * @details Whether RTP headers are prepended to DIS PDUs.
   */
  void setRtpHeaderExpected(const SFBool &value) { _rtpHeaderExpected = value; }

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details sampleRate gives either (1) sample rate in samples per second if
   * Encoding Class is encoded audio, or (2) data rate in bits per second for
   * data transmissions.
   */
  const SFInt32 &getSampleRate() const { return _sampleRate; }

  /**
   * Access: inputOutput.
   * @details sampleRate gives either (1) sample rate in samples per second if
   * Encoding Class is encoded audio, or (2) data rate in bits per second for
   * data transmissions.
   */
  void setSampleRate(const SFInt32 &value) { _sampleRate = value; }

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details Number of samples in the PDU if the Encoding Class is encoded
   * voice, otherwise the field is set to zero.
   */
  const SFInt32 &getSamples() const { return _samples; }

  /**
   * Access: inputOutput.
   * @details Number of samples in the PDU if the Encoding Class is encoded
   * voice, otherwise the field is set to zero.
   */
  void setSamples(const SFInt32 &value) { _samples = value; }

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details Simulation/exercise siteID of the participating LAN or
   * organization.
   */
  const SFInt32 &getSiteID() const { return _siteID; }

  /**
   * Access: inputOutput.
   * @details Simulation/exercise siteID of the participating LAN or
   * organization.
   */
  void setSiteID(const SFInt32 &value) { _siteID = value; }

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details Tactical Data Link (TDL) type as an enumerated value when the
   * Encoding Class is voice, raw binary, application-specific, or database
   * index representation of a TDL message.
   */
  const SFInt32 &getTdlType() const { return _tdlType; }

  /**
   * Access: inputOutput.
   * @details Tactical Data Link (TDL) type as an enumerated value when the
   * Encoding Class is voice, raw binary, application-specific, or database
   * index representation of a TDL message.
   */
  void setTdlType(const SFInt32 &value) { _tdlType = value; }

  /**
   * SFTime; access: outputOnly. Borrows the stored value.
   * @details DIS timestamp in X3D units (value 0.
   */
  const SFTime &getTimestamp() const { return _timestamp; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details DIS timestamp in X3D units (value 0.
   */
  void emitTimestamp(const SFTime &value) { _timestamp = value; }

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details Select geometry to render: -1 for no geometry, 0 for text trace, 1
   * for default geometry, (optional) higher values to render different states.
   */
  const SFInt32 &getWhichGeometry() const { return _whichGeometry; }

  /**
   * Access: inputOutput.
   * @details Select geometry to render: -1 for no geometry, 0 for text trace, 1
   * for default geometry, (optional) higher values to render different states.
   */
  void setWhichGeometry(const SFInt32 &value) { _whichGeometry = value; }

  /**
   * SFTime; access: inputOutput. Borrows the stored value.
   * @details Seconds between write updates, 0 means no writing (sending).
   */
  const SFTime &getWriteInterval() const { return _writeInterval; }

  /**
   * Access: inputOutput.
   * @details Seconds between write updates, 0 means no writing (sending).
   */
  void setWriteInterval(const SFTime &value);

  void setWriteInterval(SFTime &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setWriteInterval() for range validation.
   */

  void setWriteIntervalUnchecked(const SFTime &value);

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

  void validateRanges(std::vector<RangeDiagnostic> &out) const override;

protected:
  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesReadInterval(const SFTime &value,
                                      const std::string &nodeType,
                                      const std::string &defName,
                                      std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesWriteInterval(const SFTime &value,
                                       const std::string &nodeType,
                                       const std::string &defName,
                                       std::vector<RangeDiagnostic> &out);

private:
  static void validateReadInterval(const SFTime &value);

  static void validateWriteInterval(const SFTime &value);

  SFString _address;

  SFInt32 _applicationID;

  SharedField<MFInt32> _data;

  SFInt32 _dataLength;

  SFInt32 _encodingScheme;

  SFInt32 _entityID;

  SFVec3d _geoCoords;

  SharedField<MFString> _geoSystem;

  SFBool _isNetworkReader;

  SFBool _isNetworkWriter;

  SFBool _isRtpHeaderHeard;

  SFBool _isStandAlone;

  SFString _multicastRelayHost;

  SFInt32 _multicastRelayPort;

  NetworkModeChoices _networkMode{NetworkModeChoices::STANDALONE};

  SFInt32 _port;

  SFInt32 _radioID;

  SFTime _readInterval;

  SFBool _rtpHeaderExpected;

  SFInt32 _sampleRate;

  SFInt32 _samples;

  SFInt32 _siteID;

  SFInt32 _tdlType;

  SFTime _timestamp;

  SFInt32 _whichGeometry;

  SFTime _writeInterval;
};

} // namespace x3d::nodes
