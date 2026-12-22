// ssdp_handle_ctrlpt_msg() compared the ST header of a search reply with the
// search target only up to the length of the shorter one, or of the ST header
// for a device UDN. A search for one device was then answered by any device
// that sent the beginning of its UDN, such as "uuid:", and a search for
// version 1 of a type by a reply for version 10. The compare was also case
// sensitive, although the device compares the targets without regard to case
// and replies with its own spelling of the UDN.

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

const char kUdn[] = "uuid:2fac1234-31f8-11b4-a222-08002b34c003";
const char kDev[] = "urn:schemas-upnp-org:device:Light:1";
const char kSvc[] = "urn:schemas-upnp-org:service:Power:1";

std::atomic<int> g_results{0};

int ctrlpt_callback(Upnp_EventType type, void *, void *)
{
	if (type == UPNP_DISCOVERY_SEARCH_RESULT)
		g_results++;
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

class SsdpSearchTargetTest : public ::testing::Test
{
protected:
	void SetUp() override
	{
		if (UpnpInit2(nullptr, 0) != UPNP_E_SUCCESS)
			GTEST_SKIP() << "UpnpInit2 failed (no network?)";
		ASSERT_EQ(
			UpnpRegisterClient(ctrlpt_callback, nullptr, &handle_),
			UPNP_E_SUCCESS);
	}

	void TearDown() override { UpnpFinish(); }

	// Searches for target and returns whether a reply with the given ST
	// is passed on to the application.
	bool Accepts(const char *target, const std::string &st)
	{
		g_results = 0;
		// The M-SEARCH may not leave the host; only the search entry
		// matters.
		(void)UpnpSearchAsync(handle_, 5, target, nullptr);
		Deliver("HTTP/1.1 200 OK\r\n"
			"CACHE-CONTROL: max-age=1800\r\n"
			"EXT:\r\n"
			"LOCATION: http://127.0.0.1:1/desc.xml\r\n"
			"SERVER: test/1.0 UPnP/1.0\r\n"
			"ST: " +
			st +
			"\r\n"
			"USN: uuid:sender\r\n"
			"\r\n");
		for (int i = 0; i < 30 && g_results == 0; i++)
			std::this_thread::sleep_for(
				std::chrono::milliseconds(10));
		return g_results != 0;
	}

	UpnpClient_Handle handle_{-1};
};

} // namespace

TEST_F(SsdpSearchTargetTest, udn)
{
	EXPECT_TRUE(Accepts(kUdn, kUdn));
	EXPECT_FALSE(Accepts(kUdn, "uuid:"));
	EXPECT_FALSE(Accepts(kUdn, "uuid:2fac1234"));
	EXPECT_FALSE(Accepts(kUdn, std::string(kUdn) + "4"));
}

TEST_F(SsdpSearchTargetTest, udn_case_insensitive)
{
	EXPECT_TRUE(Accepts(kUdn, "uuid:2FAC1234-31F8-11B4-A222-08002B34C003"));
}

TEST_F(SsdpSearchTargetTest, device_type)
{
	EXPECT_TRUE(Accepts(kDev, kDev));
	EXPECT_FALSE(Accepts(kDev, "urn:schemas-upnp-org:device:"));
	EXPECT_FALSE(Accepts(kDev, "urn:schemas-upnp-org:device:Light:10"));
}

TEST_F(SsdpSearchTargetTest, service_type)
{
	EXPECT_TRUE(Accepts(kSvc, kSvc));
	EXPECT_FALSE(Accepts(kSvc, "urn:schemas-upnp-org:service:"));
	EXPECT_FALSE(Accepts(kSvc, "urn:schemas-upnp-org:service:Power:10"));
}

int main(int argc, char **argv)
{
	::testing::InitGoogleTest(&argc, argv);

	return RUN_ALL_TESTS();
}
