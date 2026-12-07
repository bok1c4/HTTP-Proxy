// Unit tests for relay(): two socketpairs stand in for the client and the
// next hop.
#include "../headers/relay.h"
#include "check.h"

#include <algorithm>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

static std::string readAll(int fd) {
  std::string out;
  char buf[8192];
  ssize_t got;
  while ((got = recv(fd, buf, sizeof(buf), 0)) > 0)
    out.append(buf, got);
  return out;
}

static void writeAll(int fd, const std::string &data) {
  size_t off = 0;
  while (off < data.size()) {
    ssize_t sent = send(fd, data.data() + off, data.size() - off, 0);
    if (sent <= 0)
      return;
    off += sent;
  }
}

static std::string pattern(size_t n) {
  std::string s(n, '\0');
  for (size_t i = 0; i < n; ++i)
    s[i] = static_cast<char>('a' + i % 26);
  return s;
}

// The client sends a request and half-closes; the server reads all of it,
// then answers in several writes and closes. Both directions must arrive
// whole, whatever their size.
static void roundTrip(size_t requestSize, size_t responseSize) {
  int client[2], server[2];
  socketpair(AF_UNIX, SOCK_STREAM, 0, client); // [0] test client, [1] proxy
  socketpair(AF_UNIX, SOCK_STREAM, 0, server); // [0] proxy, [1] test server

  std::thread proxy([&] { relay(client[1], server[0]); });

  const std::string request = pattern(requestSize);
  const std::string response = pattern(responseSize);

  std::string serverSaw;
  std::thread backend([&] {
    serverSaw = readAll(server[1]);
    // Answer in uneven pieces, like a server writing headers then body.
    size_t off = 0, piece = 1000;
    while (off < response.size()) {
      size_t len = std::min(piece, response.size() - off);
      writeAll(server[1], response.substr(off, len));
      off += len;
      piece += 3000;
    }
    shutdown(server[1], SHUT_WR);
  });

  writeAll(client[0], request);
  shutdown(client[0], SHUT_WR);
  std::string clientSaw = readAll(client[0]);

  backend.join();
  proxy.join();

  CHECK(serverSaw == request);
  CHECK(clientSaw == response);

  for (int fd : {client[0], client[1], server[0], server[1]})
    close(fd);
}

int main() {
  roundTrip(100, 100);
  // Larger than the proxy's 4096-byte buffer in each direction: the old
  // lock-step loop relayed one read of the reply, then waited for the
  // client to send again.
  roundTrip(10000, 200000);
  roundTrip(0, 5000);

  TEST_MAIN_END();
}
