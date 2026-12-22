// ssdp_request_type1() looked for ":all" and ":rootdevice" anywhere in the
// search target, before it looked for a device or service type. A target such
// as "urn:schemas-upnp-org:device:allInOne:1" was then taken as "ssdp:all": a
// device answered the search with everything it has, whatever its type, and a
// control point passed on the replies of every device.

#include "upnp.h"
#include "gtest/gtest.h"
#include <string>

extern "C" {
#include "config.h"
#include "ssdplib.h"
}

namespace
{

SsdpSearchType RequestType(std::string target)
{
	return ssdp_request_type1(&target[0]);
}

} // namespace

TEST(SsdpRequestTypeTestSuite, all)
{
	EXPECT_EQ(RequestType("ssdp:all"), SSDP_ALL);
	EXPECT_EQ(RequestType("ssdp:allx"), SSDP_SERROR);
	EXPECT_EQ(RequestType("x:all"), SSDP_SERROR);
}

TEST(SsdpRequestTypeTestSuite, rootdevice)
{
	EXPECT_EQ(RequestType("upnp:rootdevice"), SSDP_ROOTDEVICE);
	EXPECT_EQ(RequestType("ssdp:rootdevice"), SSDP_ROOTDEVICE);
	EXPECT_EQ(RequestType("upnp:rootdevices"), SSDP_SERROR);
}

TEST(SsdpRequestTypeTestSuite, type_names_with_all_or_rootdevice)
{
	EXPECT_EQ(RequestType("urn:schemas-upnp-org:device:allInOne:1"),
		SSDP_DEVICETYPE);
	EXPECT_EQ(RequestType("urn:schemas-upnp-org:service:allOff:1"),
		SSDP_SERVICE);
	EXPECT_EQ(RequestType("urn:example-com:device:rootdevice:1"),
		SSDP_DEVICETYPE);
	EXPECT_EQ(RequestType("uuid:allInOne"), SSDP_DEVICEUDN);
}

TEST(SsdpRequestTypeTestSuite, uuid_with_all)
{
	EXPECT_EQ(RequestType("uuid:x:all"), SSDP_DEVICEUDN);
}

int main(int argc, char **argv)
{
	::testing::InitGoogleTest(&argc, argv);

	return RUN_ALL_TESTS();
}
