#include <cstddef>
#include <sys/types.h>

#include "net.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <thread>

static int listen_on(uint16_t *port)
{
	int fd = socket(AF_INET, SOCK_STREAM, 0);
	if (fd < 0) {
		return -1;
	}
	int one = 1;
	setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
	sockaddr_in addr{};
	addr.sin_family = AF_INET;
	addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	addr.sin_port = 0;
	if (bind(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) < 0) {
		return -1;
	}
	if (listen(fd, 1) < 0) {
		return -1;
	}
	socklen_t len = sizeof(addr);
	if (getsockname(fd, reinterpret_cast<sockaddr *>(&addr), &len) < 0) {
		return -1;
	}
	*port = ntohs(addr.sin_port);
	return fd;
}

int main()
{
	net_init();

	socket_t refused = net_connect("127.0.0.1", 1);
	if (refused != INVALID_SOCKET) {
		std::fprintf(stderr, "refused connect returned a socket\n");
		net_close(refused);
		return 1;
	}

	uint16_t port = 0;
	int server = listen_on(&port);
	if (server < 0) {
		std::fprintf(stderr, "listen failed\n");
		return 1;
	}
	std::thread accepter([&]() {
		int client = accept(server, nullptr, nullptr);
		if (client >= 0) {
			close(client);
		}
	});

	socket_t opened = net_connect("127.0.0.1", port);
	accepter.join();
	close(server);
	if (opened == INVALID_SOCKET) {
		std::fprintf(stderr, "accepted connect was reported as failed\n");
		return 1;
	}
	net_close(opened);
	std::puts("droidcam connect ok");
	return 0;
}
