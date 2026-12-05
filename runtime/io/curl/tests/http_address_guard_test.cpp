// Exercise the private resolved-address classifier without opening a socket.
#include "doctest/doctest.h"
#include "../HttpResolver.cpp"


TEST_CASE("special-purpose IPv4 ranges are blocked in every IPv6 embedding") {
  using namespace x3d::runtime::io::curl;
  for (std::uint32_t address : {
           0xE0000000u, 0xEFFFFFFFu, // multicast endpoints
           0xF0000000u, 0xFFFFFFFFu, // reserved endpoints and limited broadcast
           0xC0000000u, 0xC00000FFu, // protocol assignments endpoints
           0xC6120000u, 0xC613FFFFu  // benchmarking endpoints
       }) {
    REQUIRE((isBlockedV4(address)));
    sockaddr_in v4{};
    v4.sin_family = AF_INET;
    v4.sin_addr.s_addr = htonl(address);
    REQUIRE((isBlockedSockaddr(reinterpret_cast<const sockaddr*>(&v4))));

    // All supported IPv4-embedding forms must apply the same IPv4 policy.
    for (int prefix = 0; prefix < 3; ++prefix) {
      sockaddr_in6 v6{};
      v6.sin6_family = AF_INET6;
      auto* bytes = v6.sin6_addr.s6_addr;
      if (prefix == 1) bytes[10] = bytes[11] = 0xFF;
      if (prefix == 2) { bytes[1] = 0x64; bytes[2] = 0xFF; bytes[3] = 0x9B; }
      for (int i = 0; i < 4; ++i)
        bytes[12 + i] = static_cast<unsigned char>(address >> (24 - 8 * i));
      REQUIRE((isBlockedSockaddr(reinterpret_cast<const sockaddr*>(&v6))));
    }
  }
}

TEST_CASE("addresses just outside the blocked ranges are allowed") {
  using namespace x3d::runtime::io::curl;
  for (std::uint32_t address : {0xDFFFFFFFu, 0xC0000100u,
                                0xC611FFFFu, 0xC6140000u, 0x08080808u})
    REQUIRE((!isBlockedV4(address)));
}

TEST_CASE("translated, local NAT64, 6to4 and Teredo IPv6 forms apply the IPv4 policy") {
  using namespace x3d::runtime::io::curl;
  const std::uint32_t loopback = 0x7F000001u, publicV4 = 0x08080808u;
  auto put = [](unsigned char *b, std::size_t at, std::uint32_t v4) {
    for (int i = 0; i < 4; ++i) b[at + i] = static_cast<unsigned char>(v4 >> (24 - 8 * i));
  };
  for (const std::uint32_t v4 : {loopback, publicV4}) {
    const bool blocked = v4 == loopback;
    unsigned char translated[16] = {};
    translated[8] = translated[9] = 0xFF;
    put(translated, 12, v4);
    CHECK(isBlockedV6(translated) == blocked);
    unsigned char localNat64[16] = {0x00, 0x64, 0xFF, 0x9B, 0x00, 0x01};
    put(localNat64, 12, v4);
    CHECK(isBlockedV6(localNat64) == blocked);
    unsigned char sixToFour[16] = {0x20, 0x02};
    put(sixToFour, 2, v4);
    CHECK(isBlockedV6(sixToFour) == blocked);
    unsigned char teredo[16] = {0x20, 0x01, 0x00, 0x00};
    put(teredo, 4, publicV4);
    put(teredo, 12, ~v4);
    CHECK(isBlockedV6(teredo) == blocked);
  }
  unsigned char multicast[16] = {0xFF, 0x02};
  CHECK(isBlockedV6(multicast));
  unsigned char siteLocal[16] = {0xFE, 0xC0};
  CHECK(isBlockedV6(siteLocal));
}
