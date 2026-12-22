/* test_ssdp_search_after_reply.c
 *
 * Regression test: a search request must not get lost while the device
 * replies to another one.
 *
 * The replies are sent from the SSDP port, with a socket which is opened for
 * each of them. It is bound to the same port as the socket that receives the
 * requests, so a request sent to the address of the device while it was open
 * could be queued on it, and was discarded when it was closed.
 *
 * Test case: send searches with MX: 1, each one as soon as the reply to the
 * last one arrives, while the socket which sent it may still be open. Every
 * search must get a reply.
 *
 * Pre-fix: one of the searches gets no reply.
 */

#include "upnp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
	#include <arpa/inet.h>
	#include <netinet/in.h>
	#include <sys/socket.h>
	#include <sys/time.h>
	#include <unistd.h>
#endif

#define REPLY_TIMEOUT_SEC 4
#define SEARCHES 200

static const char DEVICE_DESC[] =
	"<?xml version=\"1.0\"?>"
	"<root xmlns=\"urn:schemas-upnp-org:device-1-0\">"
	"<specVersion><major>1</major><minor>0</minor></specVersion>"
	"<device>"
	"<deviceType>urn:schemas-upnp-org:device:Basic:1</deviceType>"
	"<friendlyName>again</friendlyName>"
	"<manufacturer>Test</manufacturer>"
	"<modelName>Test</modelName>"
	"<UDN>uuid:again-0000-0000-0000-000000000000</UDN>"
	"</device>"
	"</root>";

#ifndef _WIN32

static int device_callback(Upnp_EventType t, void *e, void *c)
{
	(void)t;
	(void)e;
	(void)c;
	return 0;
}

/* Send a unicast M-SEARCH to the SSDP port of server_ip.
 * Returns 1 if a reply mentioning our UDN arrives within the timeout, 0 if
 * not, -1 on socket error. */
static int search_replied(const char *server_ip)
{
	static const char req[] = "M-SEARCH * HTTP/1.1\r\n"
				  "HOST: 239.255.255.250:1900\r\n"
				  "MAN: \"ssdp:discover\"\r\n"
				  "MX: 1\r\n"
				  "ST: upnp:rootdevice\r\n\r\n";
	int fd;
	int found = 0;
	char resp[2048];
	struct sockaddr_in addr;
	struct timeval tv;
	ssize_t n;

	fd = socket(AF_INET, SOCK_DGRAM, 0);
	if (fd < 0)
		return -1;
	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_port = htons(1900);
	if (inet_pton(AF_INET, server_ip, &addr.sin_addr) != 1) {
		close(fd);
		return -1;
	}
	tv.tv_sec = REPLY_TIMEOUT_SEC;
	tv.tv_usec = 0;
	if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) != 0) {
		close(fd);
		return -1;
	}
	if (sendto(fd,
		    req,
		    sizeof(req) - 1,
		    0,
		    (struct sockaddr *)&addr,
		    sizeof(addr)) < 0) {
		close(fd);
		return -1;
	}
	while ((n = recv(fd, resp, sizeof(resp) - 1, 0)) > 0) {
		resp[n] = '\0';
		if (strstr(resp, "uuid:again-")) {
			found = 1;
			break;
		}
	}
	close(fd);

	return found;
}

int main(void)
{
	int rc;
	int result = 0;
	int i;
	int r;
	UpnpDevice_Handle handle = -1;
	const char *server_ip;

	rc = UpnpInit2(NULL, 0);
	if (rc != UPNP_E_SUCCESS) {
		fprintf(stderr,
			"UpnpInit2 failed (%d); skipping (no network?)\n",
			rc);
		return EXIT_SUCCESS;
	}
	server_ip = UpnpGetServerIpAddress();
	if (!server_ip) {
		fprintf(stderr, "Could not determine server address\n");
		UpnpFinish();
		return EXIT_FAILURE;
	}
	rc = UpnpRegisterRootDevice2(UPNPREG_BUF_DESC,
		DEVICE_DESC,
		sizeof(DEVICE_DESC) - 1,
		1,
		device_callback,
		NULL,
		&handle);
	if (rc != UPNP_E_SUCCESS) {
		fprintf(stderr, "UpnpRegisterRootDevice2 failed: %d\n", rc);
		UpnpFinish();
		return EXIT_FAILURE;
	}

	r = search_replied(server_ip);
	if (r != 1) {
		fprintf(stderr,
			"The first search got no reply (%d); skipping "
			"(environment?)\n",
			r);
		UpnpUnRegisterRootDevice(handle);
		UpnpFinish();
		return EXIT_SUCCESS;
	}
	for (i = 2; i <= SEARCHES; i++) {
		r = search_replied(server_ip);
		if (r != 1) {
			printf("Search %d got no reply (%d)\n", i, r);
			result = 1;
			break;
		}
	}
	if (result == 0)
		printf("%d searches -> replied\n", SEARCHES);

	UpnpUnRegisterRootDevice(handle);
	UpnpFinish();
	return result ? EXIT_FAILURE : EXIT_SUCCESS;
}

#else /* _WIN32 */

int main(void)
{
	/* Raw POSIX sockets; not exercised on Windows. */
	(void)DEVICE_DESC;
	return EXIT_SUCCESS;
}

#endif /* !_WIN32 */
