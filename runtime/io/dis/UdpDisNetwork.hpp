// §28 DIS over UDP: a dis::Network whose channels are UDP sockets (asio) and
// whose PDUs are IEEE 1278.1 version 6 (open-dis-cpp). Library headers stay
// private to UdpDisNetwork.cpp. See ADR-0092.
#ifndef X3D_RUNTIME_IO_DIS_UDP_DIS_NETWORK_HPP
#define X3D_RUNTIME_IO_DIS_UDP_DIS_NETWORK_HPP

#include "DisPdu.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace x3d::runtime::io::dis {

/**
 * @brief A UDP DIS transport. Each Endpoint opens one socket bound to its
 *        port. A multicast address joins the group with loopback on; a
 *        broadcast address enables broadcast; other addresses are unicast
 *        peers. When a multicast join fails and the Endpoint names a
 *        multicastRelayHost, the channel exchanges unicast datagrams with the
 *        relay instead. Sends on an Endpoint with rtpHeaderExpected carry a
 *        12-byte RTP header; received datagrams with an RTP header are
 *        unwrapped and flagged whatever the Endpoint says.
 */
std::shared_ptr<x3d::runtime::dis::Network> makeUdpDisNetwork();

/** @brief Encode a PDU as IEEE 1278.1 version 6 bytes. */
std::vector<std::uint8_t> encodePdu(const x3d::runtime::dis::Pdu &pdu);

/**
 * @brief Decode IEEE 1278.1 bytes. Returns nothing for a PDU type the X3D DIS
 *        nodes do not read, or a datagram shorter than its counts declare.
 */
std::optional<x3d::runtime::dis::Pdu> decodePdu(const std::uint8_t *data, std::size_t size);

/**
 * @brief The length of the RTP header (RFC 3550) a datagram starts with: 12
 *        octets, 4 per CSRC and the extension header when its bit is set.
 *        0 when the datagram does not start with an RTP version-2 header.
 */
std::size_t rtpHeaderLength(const std::uint8_t *data, std::size_t size);

} // namespace x3d::runtime::io::dis

#endif // X3D_RUNTIME_IO_DIS_UDP_DIS_NETWORK_HPP
