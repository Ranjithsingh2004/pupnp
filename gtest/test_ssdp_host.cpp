// The SSDP server ignored messages whose HOST header had no port. The UPnP
// Device Architecture says that "If the port number (":1900") is omitted, the
// receiver MUST assume the default SSDP port number of 1900" (version 1.1,
// sections 1.2.2, 1.2.3 and 1.3.2).
//
// The executable is linked with -Wl,--wrap=ssdp_handle_device_request, to
// count the requests that pass the checks of the server.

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

void __wrap_ssdp_handle_device_request(
	http_message_t *hmsg, struct sockaddr_storage *dest_addr);
}

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

namespace
{

// ST of the M-SEARCHes sent here; other hosts may be searching too.
const char kTarget[] = "uuid:test-ssdp-host";

std::atomic<int> g_requests{0};

} // namespace

void __wrap_ssdp_handle_device_request(
	http_message_t *hmsg, struct sockaddr_storage *)
{
	memptr st;
	if (httpmsg_find_hdr(hmsg, HDR_ST, &st) != nullptr &&
		memptr_cmp(&st, kTarget) == 0)
		g_requests++;
}

namespace
{

class SsdpHostTest : public ::testing::Test
{
protected:
	void SetUp() override
	{
		if (UpnpInit2(nullptr, 0) != UPNP_E_SUCCESS)
			GTEST_SKIP() << "UpnpInit2 failed (no network?)";
		sock_ = socket(AF_INET, SOCK_DGRAM, 0);
		ASSERT_GE(sock_, 0);
		addr_.sin_family = AF_INET;
		addr_.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		socklen_t len = sizeof(addr_);
		ASSERT_EQ(
			bind(sock_, reinterpret_cast<sockaddr *>(&addr_), len),
			0);
		ASSERT_EQ(getsockname(sock_,
				  reinterpret_cast<sockaddr *>(&addr_),
				  &len),
			0);
	}

	void TearDown() override
	{
		if (sock_ >= 0)
			close(sock_);
		UpnpFinish();
	}

	// Has the server read an M-SEARCH with the given HOST header and
	// returns whether it handles the request.
	bool Accepts(const std::string &host)
	{
		const std::string req = "M-SEARCH * HTTP/1.1\r\n"
					"HOST: " +
					host +
					"\r\n"
					"MAN: \"ssdp:discover\"\r\n"
					"MX: 1\r\n"
					"ST: " +
					std::string(kTarget) +
					"\r\n"
					"\r\n";
		g_requests = 0;
		EXPECT_EQ(sendto(sock_,
				  req.data(),
				  req.size(),
				  0,
				  reinterpret_cast<sockaddr *>(&addr_),
				  sizeof(addr_)),
			static_cast<ssize_t>(req.size()));
		EXPECT_EQ(readFromSSDPSocket(sock_), 0);
		for (int i = 0; i < 30 && g_requests == 0; i++)
			std::this_thread::sleep_for(
				std::chrono::milliseconds(10));
		return g_requests != 0;
	}

	int sock_{-1};
	sockaddr_in addr_{};
};

} // namespace

TEST_F(SsdpHostTest, with_port)
{
	EXPECT_TRUE(Accepts("239.255.255.250:1900"));
	EXPECT_TRUE(Accepts("[FF02::C]:1900"));
	EXPECT_TRUE(Accepts("[ff05::c]:1900"));
}

TEST_F(SsdpHostTest, without_port)
{
	EXPECT_TRUE(Accepts("239.255.255.250"));
	EXPECT_TRUE(Accepts("[FF02::C]"));
	EXPECT_TRUE(Accepts("[ff05::c]"));
}

TEST_F(SsdpHostTest, other_hosts)
{
	EXPECT_FALSE(Accepts("239.255.255.250:1901"));
	EXPECT_FALSE(Accepts("239.255.255.250:"));
	EXPECT_FALSE(Accepts("239.255.255.25"));
	EXPECT_FALSE(Accepts("239.255.255.2500"));
	EXPECT_FALSE(Accepts("[FF02::CC]"));
	EXPECT_FALSE(Accepts("192.0.2.1:1900"));
	EXPECT_FALSE(Accepts(":1900"));
}

int main(int argc, char **argv)
{
	::testing::InitGoogleTest(&argc, argv);

	return RUN_ALL_TESTS();
}
