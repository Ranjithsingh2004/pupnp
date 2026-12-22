// regression: issue #379
// gena_validate_delivery_urls() must accept cross-subnet delivery URLs when
// both the device and the subscriber are on RFC 1918 private addresses.
//
// Root cause: the CallStranger fix (PR #181) checks the delivery URL against
// the device's configured netmask. In a multicast-routed environment the
// device (192.168.10.34/24) and the subscriber (192.168.27.65/24) can be on
// different /24 subnets but still both within the 192.168/16 private range.
// The UPnP spec says "for private networks the delivery URL must adhere to
// the RFC 1918 ranges", not "must be on the same subnet".

#include "gtest/gtest.h"
#include <sys/socket.h>

extern "C" {
#include "sock.h"
#include "upnpapi.h"
#include "uri.h"
}

#include <arpa/inet.h>
#include <cstring>
#include <netinet/in.h>

// Forward-declare the internal function (not exported in gena.h)
extern "C" int gena_validate_delivery_urls(SOCKINFO *info, URL_list *url_list);

static SOCKINFO make_sockinfo_ipv4(const char *peer_ip)
{
	SOCKINFO info{};
	auto *sa =
		reinterpret_cast<struct sockaddr_in *>(&info.foreign_sockaddr);
	sa->sin_family = AF_INET;
	inet_pton(AF_INET, peer_ip, &sa->sin_addr);
	info.foreign_sockaddr.ss_family = AF_INET;
	return info;
}

static URL_list make_url_list_ipv4(const char *delivery_ip)
{
	URL_list list{};
	list.size = 1;
	list.parsedURLs = new uri_type[1]{};
	auto *sa = reinterpret_cast<struct sockaddr_in *>(
		&list.parsedURLs[0].hostport.IPaddress);
	sa->sin_family = AF_INET;
	inet_pton(AF_INET, delivery_ip, &sa->sin_addr);
	return list;
}

class GenaValidateDeliveryUrlsTest : public ::testing::Test
{
protected:
	void TearDown() override
	{
		delete[] url_list_.parsedURLs;
		url_list_.parsedURLs = nullptr;
	}

	SOCKINFO info_{};
	URL_list url_list_{};
};

// Regression guard: same /24 subnet — must still be accepted after the fix.
TEST_F(GenaValidateDeliveryUrlsTest, same_subnet_accepted)
{
	strncpy(gIF_IPV4, "192.168.10.34", sizeof(gIF_IPV4));
	strncpy(gIF_IPV4_NETMASK, "255.255.255.0", sizeof(gIF_IPV4_NETMASK));
	info_ = make_sockinfo_ipv4("192.168.10.1");
	url_list_ = make_url_list_ipv4("192.168.10.100");

	EXPECT_EQ(gena_validate_delivery_urls(&info_, &url_list_), 0);
}

// Core regression: cross-subnet but same RFC 1918 192.168/16 block.
TEST_F(GenaValidateDeliveryUrlsTest, cross_subnet_same_rfc1918_192_168_accepted)
{
	strncpy(gIF_IPV4, "192.168.10.34", sizeof(gIF_IPV4));
	strncpy(gIF_IPV4_NETMASK, "255.255.255.0", sizeof(gIF_IPV4_NETMASK));
	info_ = make_sockinfo_ipv4("192.168.10.1");
	url_list_ = make_url_list_ipv4("192.168.27.65");

	EXPECT_EQ(gena_validate_delivery_urls(&info_, &url_list_), 0);
}

// Cross-RFC1918-class: device on 10/8, delivery on 192.168/16 — both private.
TEST_F(GenaValidateDeliveryUrlsTest, cross_rfc1918_class_10_to_192_accepted)
{
	strncpy(gIF_IPV4, "10.0.1.1", sizeof(gIF_IPV4));
	strncpy(gIF_IPV4_NETMASK, "255.0.0.0", sizeof(gIF_IPV4_NETMASK));
	info_ = make_sockinfo_ipv4("10.0.0.1");
	url_list_ = make_url_list_ipv4("192.168.27.65");

	EXPECT_EQ(gena_validate_delivery_urls(&info_, &url_list_), 0);
}

// Regression guard: public delivery URL must always be rejected.
TEST_F(GenaValidateDeliveryUrlsTest, public_delivery_url_rejected)
{
	strncpy(gIF_IPV4, "192.168.10.34", sizeof(gIF_IPV4));
	strncpy(gIF_IPV4_NETMASK, "255.255.255.0", sizeof(gIF_IPV4_NETMASK));
	info_ = make_sockinfo_ipv4("192.168.10.1");
	url_list_ = make_url_list_ipv4("203.0.113.5");

	EXPECT_EQ(gena_validate_delivery_urls(&info_, &url_list_), -1);
}

// IPv6: the delivery URL has to be in the network of the interface address of
// the same scope, link-local or ULA/GUA.
//
// gena_validate_delivery_urls() rejected every delivery URL unless the
// interface had an address of both scopes, so a host with only a link-local
// address, as on a network without an IPv6 router, refused all IPv6
// subscriptions.
class GenaValidateDeliveryUrlsIpv6Test : public ::testing::Test
{
protected:
	void SetUp() override { SetInterface("", 0, "", 0); }

	void TearDown() override { SetInterface("", 0, "", 0); }

	static void SetInterface(const char *lla,
		unsigned lla_prefix,
		const char *ula_gua,
		unsigned ula_gua_prefix)
	{
		strncpy(gIF_IPV6, lla, sizeof(gIF_IPV6) - 1);
		gIF_IPV6_PREFIX_LENGTH = lla_prefix;
		strncpy(gIF_IPV6_ULA_GUA,
			ula_gua,
			sizeof(gIF_IPV6_ULA_GUA) - 1);
		gIF_IPV6_ULA_GUA_PREFIX_LENGTH = ula_gua_prefix;
	}

	static int Validate(const char *delivery_ip)
	{
		SOCKINFO info{};
		info.foreign_sockaddr.ss_family = AF_INET6;
		uri_type url{};
		auto *sa = reinterpret_cast<struct sockaddr_in6 *>(
			&url.hostport.IPaddress);
		sa->sin6_family = AF_INET6;
		EXPECT_EQ(inet_pton(AF_INET6, delivery_ip, &sa->sin6_addr), 1);
		URL_list list{};
		list.size = 1;
		list.parsedURLs = &url;
		return gena_validate_delivery_urls(&info, &list);
	}
};

TEST_F(GenaValidateDeliveryUrlsIpv6Test, both_scopes)
{
	SetInterface("fe80::1", 64, "2001:db8:0:1::1", 64);
	EXPECT_EQ(Validate("fe80::2"), 0);
	EXPECT_EQ(Validate("2001:db8:0:1::2"), 0);
	EXPECT_EQ(Validate("2001:db8:0:2::2"), -1);
}

TEST_F(GenaValidateDeliveryUrlsIpv6Test, link_local_only)
{
	SetInterface("fe80::1", 64, "", 0);
	EXPECT_EQ(Validate("fe80::2"), 0);
	EXPECT_EQ(Validate("2001:db8:0:1::2"), -1);
}

TEST_F(GenaValidateDeliveryUrlsIpv6Test, ula_gua_only)
{
	SetInterface("", 0, "2001:db8:0:1::1", 64);
	EXPECT_EQ(Validate("2001:db8:0:1::2"), 0);
	EXPECT_EQ(Validate("fe80::2"), -1);
}

TEST_F(GenaValidateDeliveryUrlsIpv6Test, no_address)
{
	EXPECT_EQ(Validate("fe80::2"), -1);
	EXPECT_EQ(Validate("2001:db8:0:1::2"), -1);
}

int main(int argc, char **argv)
{
	::testing::InitGoogleTest(&argc, argv);
	return RUN_ALL_TESTS();
}
