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
using x3d::core::MFString;
using x3d::core::NetworkModeChoices;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFFloat;
using x3d::core::SFInt32;
using x3d::core::SFString;
using x3d::core::SFTime;
using x3d::core::SFVec3d;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class ReceiverPdu
 * @brief ReceiverPdu is a networked Protocol Data Unit (PDU) information node
 * that transmits the state of radio frequency (RF) receivers modeled in a
 * simulation.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/dis.html#ReceiverPdu
 */
class ReceiverPdu : public virtual X3DNetworkSensorNode,
                    public virtual X3DBoundedObject {
public:
  ReceiverPdu();

  ~ReceiverPdu();

  static SFString getDefaultAddress();

  static SFInt32 getDefaultApplicationID();

  static SFInt32 getDefaultEntityID();

  static SFVec3d getDefaultGeoCoords();

  static MFString getDefaultGeoSystem();

  static SFInt32 getDefaultMulticastRelayPort();

  static NetworkModeChoices getDefaultNetworkMode();

  static SFInt32 getDefaultPort();

  static SFInt32 getDefaultRadioID();

  static SFTime getDefaultReadInterval();

  static SFFloat getDefaultReceivedPower();

  static SFInt32 getDefaultReceiverState();

  static SFBool getDefaultRtpHeaderExpected();

  static SFInt32 getDefaultSiteID();

  static SFInt32 getDefaultTransmitterApplicationID();

  static SFInt32 getDefaultTransmitterEntityID();

  static SFInt32 getDefaultTransmitterRadioID();

  static SFInt32 getDefaultTransmitterSiteID();

  static SFInt32 getDefaultWhichGeometry();

  static SFTime getDefaultWriteInterval();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "DIS"; }

  static int componentLevel() { return 1; }

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details Multicast network address, or else 'localhost'; Example: 224.
   */
  const SFString &getAddress() const { return _address; }

  /**
   * Access: inputOutput.
   * @details Multicast network address, or else 'localhost'; Example: 224.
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
  void shareGeoSystem(const ReceiverPdu &source) {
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
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details receivedPower indicates radio frequency (RF) power received, in
   * units of decibel-milliwatts (dBm), after applying any propagation loss and
   * antenna gain.
   */
  const SFFloat &getReceivedPower() const { return _receivedPower; }

  /**
   * Access: inputOutput.
   * @details receivedPower indicates radio frequency (RF) power received, in
   * units of decibel-milliwatts (dBm), after applying any propagation loss and
   * antenna gain.
   */
  void setReceivedPower(const SFFloat &value) { _receivedPower = value; }

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details receiverState indicates if receiver is currently idle or busy via
   * one of these enumerated values: 0 = off, 1 = on but not receiving, or 2 =
   * on and receiving.
   */
  const SFInt32 &getReceiverState() const { return _receiverState; }

  /**
   * Access: inputOutput.
   * @details receiverState indicates if receiver is currently idle or busy via
   * one of these enumerated values: 0 = off, 1 = on but not receiving, or 2 =
   * on and receiving.
   */
  void setReceiverState(const SFInt32 &value) { _receiverState = value; }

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
   * @details Simulation/exercise transmitterApplicationID is unique for
   * transmitter application at that site.
   */
  const SFInt32 &getTransmitterApplicationID() const {
    return _transmitterApplicationID;
  }

  /**
   * Access: inputOutput.
   * @details Simulation/exercise transmitterApplicationID is unique for
   * transmitter application at that site.
   */
  void setTransmitterApplicationID(const SFInt32 &value) {
    _transmitterApplicationID = value;
  }

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details Simulation/exercise transmitterEntityID is a unique ID for a
   * single entity within that application.
   */
  const SFInt32 &getTransmitterEntityID() const { return _transmitterEntityID; }

  /**
   * Access: inputOutput.
   * @details Simulation/exercise transmitterEntityID is a unique ID for a
   * single entity within that application.
   */
  void setTransmitterEntityID(const SFInt32 &value) {
    _transmitterEntityID = value;
  }

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details Identifies a particular radio within a given entity.
   */
  const SFInt32 &getTransmitterRadioID() const { return _transmitterRadioID; }

  /**
   * Access: inputOutput.
   * @details Identifies a particular radio within a given entity.
   */
  void setTransmitterRadioID(const SFInt32 &value) {
    _transmitterRadioID = value;
  }

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details Simulation/exercise transmitterSiteID of the participating LAN or
   * organization.
   */
  const SFInt32 &getTransmitterSiteID() const { return _transmitterSiteID; }

  /**
   * Access: inputOutput.
   * @details Simulation/exercise transmitterSiteID of the participating LAN or
   * organization.
   */
  void setTransmitterSiteID(const SFInt32 &value) {
    _transmitterSiteID = value;
  }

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

  SFFloat _receivedPower;

  SFInt32 _receiverState;

  SFBool _rtpHeaderExpected;

  SFInt32 _siteID;

  SFTime _timestamp;

  SFInt32 _transmitterApplicationID;

  SFInt32 _transmitterEntityID;

  SFInt32 _transmitterRadioID;

  SFInt32 _transmitterSiteID;

  SFInt32 _whichGeometry;

  SFTime _writeInterval;
};

} // namespace x3d::nodes
