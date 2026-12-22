// ssdp_handle_ctrlpt_msg() dropped a search reply or advertisement when its
// CACHE-CONTROL header held anything besides max-age. The UPnP Device
// Architecture says of this header that other directives "MUST be ignored when
// received" (version 1.1, sections 1.2.2 and 1.3.3).

#include "upnp.h"
#include "gtest/gtest.h"
#include <atomic>
#include <chrono>
#include <string>
#include <thread>

extern "C" {
#include "config.h"
#include "httpparser.h"
#include "ssdplib.h"
}

#include <arpa/inet.h>
#include <netinet/in.h>

namespace
{

std::atomic<int> g_expires{0};

int ctrlpt_callback(Upnp_EventType type, void *event, void *)
{
	if (type == UPNP_DISCOVERY_SEARCH_RESULT)
		g_expires = UpnpDiscovery_get_Expires(
			static_cast<const UpnpDiscovery *>(event));
	return 0;
}

// Parses a message the way readFromSSDPSocket() does and hands it to the
// control point.
void Deliver(const std::string &msg)
{
	http_parser_t parser;
	parser_response_init(&parser, HTTPMETHOD_MSEARCH);
	ASSERT_EQ(
		parser_append(&parser, msg.data(), msg.size()), PARSE_SUCCESS);
	sockaddr_storage from{};
	auto *sin = reinterpret_cast<sockaddr_in *>(&from);
	sin->sin_family = AF_INET;
	sin->sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	sin->sin_port = htons(1900);
	ssdp_handle_ctrlpt_msg(&parser.msg, &from, 0);
	httpmsg_destroy(&parser.msg);
}

class SsdpMaxAgeTest : public ::testing::Test
{
protected:
	void SetUp() override
	{
		if (UpnpInit2(nullptr, 0) != UPNP_E_SUCCESS)
			GTEST_SKIP() << "UpnpInit2 failed (no network?)";
		ASSERT_EQ(
			UpnpRegisterClient(ctrlpt_callback, nullptr, &handle_),
			UPNP_E_SUCCESS);
		// The M-SEARCH may not leave the host; only the search entry
		// matters.
		(void)UpnpSearchAsync(handle_, 10, "ssdp:all", nullptr);
	}

	void TearDown() override { UpnpFinish(); }

	// Returns the expiration time that the application gets from a reply
	// with the given CACHE-CONTROL header, or 0 if the reply is dropped.
	int Expires(const std::string &cache_control)
	{
		g_expires = 0;
		Deliver("HTTP/1.1 200 OK\r\n"
			"CACHE-CONTROL: " +
			cache_control +
			"\r\n"
			"EXT:\r\n"
			"LOCATION: http://127.0.0.1:1/desc.xml\r\n"
			"SERVER: test/1.0 UPnP/1.0\r\n"
			"ST: upnp:rootdevice\r\n"
			"USN: uuid:test::upnp:rootdevice\r\n"
			"\r\n");
		for (int i = 0; i < 30 && g_expires == 0; i++)
			std::this_thread::sleep_for(
				std::chrono::milliseconds(10));
		return g_expires;
	}

	UpnpClient_Handle handle_{-1};
};

} // namespace

TEST_F(SsdpMaxAgeTest, max_age_alone)
{
	EXPECT_EQ(Expires("max-age=1800"), 1800);
	EXPECT_EQ(Expires("Max-Age = 1801"), 1801);
}

TEST_F(SsdpMaxAgeTest, other_directives_are_ignored)
{
	EXPECT_EQ(Expires("max-age=1800, must-revalidate"), 1800);
	EXPECT_EQ(Expires("public,max-age=1801"), 1801);
	EXPECT_EQ(Expires("public, max-age=1802 ,no-transform"), 1802);
	EXPECT_EQ(Expires(", max-age=1803,"), 1803);
	EXPECT_EQ(Expires("no-cache=\"Ext, max-age=5\", max-age=1804"), 1804);
	EXPECT_EQ(Expires("s-maxage=5, x-max-age=6, max-age=1805"), 1805);
}

TEST_F(SsdpMaxAgeTest, no_valid_max_age)
{
	EXPECT_EQ(Expires("no-cache"), 0);
	EXPECT_EQ(Expires("max-age=18x"), 0);
	EXPECT_EQ(Expires("max-age=1800 5"), 0);
	EXPECT_EQ(Expires("max-age=99999999999"), 0);
	EXPECT_EQ(Expires("ext=\"max-age=1800\""), 0);
}

int main(int argc, char **argv)
{
	::testing::InitGoogleTest(&argc, argv);

	return RUN_ALL_TESTS();
}
