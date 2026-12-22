// UpnpGetIfInfo() has one place for an IPv6 ULA or GUA and prefers a ULA: it is
// meant to keep a GUA only "while no ULA is found". It checked that on
// gIF_IPV6_ULA_GUA, which is not set before all addresses were seen, so a GUA
// listed after a ULA replaced it.
//
// The executable is linked with -Wl,--wrap=getifaddrs and --wrap=freeifaddrs,
// to give UpnpGetIfInfo() an interface with the addresses of the test.

#include "upnp.h"
#include "gtest/gtest.h"
#include <cstring>
#include <string>
#include <vector>

extern "C" {
#include "config.h"
#include "upnpapi.h"

#include <ifaddrs.h>

int __wrap_getifaddrs(struct ifaddrs **ifap);
void __wrap_freeifaddrs(struct ifaddrs *ifa);
}

#include <arpa/inet.h>
#include <net/if.h>
#include <netinet/in.h>

namespace
{

char g_name[] = "test0";
std::vector<sockaddr_in6> g_addrs;
std::vector<sockaddr_in6> g_masks;
std::vector<ifaddrs> g_ifaddrs;

// Gives the interface these addresses, all of them with a /64 prefix.
void SetAddresses(const std::vector<std::string> &addrs)
{
	const size_t n = addrs.size();
	g_addrs.assign(n, sockaddr_in6{});
	g_masks.assign(n, sockaddr_in6{});
	g_ifaddrs.assign(n, ifaddrs{});
	for (size_t i = 0; i < n; i++) {
		g_addrs[i].sin6_family = AF_INET6;
		ASSERT_EQ(inet_pton(AF_INET6,
				  addrs[i].c_str(),
				  &g_addrs[i].sin6_addr),
			1);
		g_masks[i].sin6_family = AF_INET6;
		memset(&g_masks[i].sin6_addr, 0xff, 8);
		g_ifaddrs[i].ifa_next = i + 1 < n ? &g_ifaddrs[i + 1] : nullptr;
		g_ifaddrs[i].ifa_name = g_name;
		g_ifaddrs[i].ifa_flags = IFF_UP | IFF_MULTICAST;
		g_ifaddrs[i].ifa_addr =
			reinterpret_cast<sockaddr *>(&g_addrs[i]);
		g_ifaddrs[i].ifa_netmask =
			reinterpret_cast<sockaddr *>(&g_masks[i]);
	}
}

} // namespace

int __wrap_getifaddrs(struct ifaddrs **ifap)
{
	*ifap = g_ifaddrs.data();
	return 0;
}

void __wrap_freeifaddrs(struct ifaddrs *) {}

TEST(UpnpGetIfInfoTestSuite, ula_before_gua)
{
	SetAddresses({"fe80::1", "fd00:1::1", "2001:db8::1"});
	ASSERT_EQ(UpnpGetIfInfo(nullptr), UPNP_E_SUCCESS);
	EXPECT_STREQ(gIF_IPV6, "fe80::1");
	EXPECT_STREQ(gIF_IPV6_ULA_GUA, "fd00:1::1");
	EXPECT_EQ(gIF_IPV6_ULA_GUA_PREFIX_LENGTH, 64u);
}

TEST(UpnpGetIfInfoTestSuite, ula_after_gua)
{
	SetAddresses({"2001:db8::1", "fd00:1::1", "fe80::1"});
	ASSERT_EQ(UpnpGetIfInfo(nullptr), UPNP_E_SUCCESS);
	EXPECT_STREQ(gIF_IPV6_ULA_GUA, "fd00:1::1");
}

TEST(UpnpGetIfInfoTestSuite, gua_without_ula)
{
	SetAddresses({"2001:db8::1", "fe80::1"});
	ASSERT_EQ(UpnpGetIfInfo(nullptr), UPNP_E_SUCCESS);
	EXPECT_STREQ(gIF_IPV6_ULA_GUA, "2001:db8::1");
}

int main(int argc, char **argv)
{
	::testing::InitGoogleTest(&argc, argv);

	return RUN_ALL_TESTS();
}
