// Unit tests for relay(): socketpairs stand in for the client, the hops
// and the server.
#include "../headers/relay.h"
#include "check.h"

#include <algorithm>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <vector>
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

// Copies one direction of a link between two hops and keeps what it saw,
// optionally flipping one byte: an observer or attacker on the wire.
struct Tap {
  std::string seen;
  long flipAt = -1;

  void run(int in, int out) {
    char buf[4096];
    ssize_t got;
    long offset = 0;
    while ((got = recv(in, buf, sizeof(buf), 0)) > 0) {
      if (flipAt >= offset && flipAt < offset + got)
        buf[flipAt - offset] ^= 0x01;
      seen.append(buf, got);
      offset += got;
      writeAll(out, std::string(buf, got));
    }
    shutdown(out, SHUT_WR);
  }
};

struct ChainResult {
  std::string serverSaw, clientSaw, wireForward, wireBackward;
};

// client -> entry -> [tap] -> middle -> exit -> server, each hop a relay()
// with the Layers main.cpp would give it.
static ChainResult runChain(const std::string &request,
                            const std::string &response,
                            long flipForwardAt = -1) {
  std::vector<onion::HopKeys> keys;
  for (int i = 0; i < 3; ++i)
    keys.push_back(onion::generateHopKeys());

  // Links: client|entry, entry|tapA, tapB|middle, middle|exit, exit|server
  int link[5][2];
  for (auto &l : link)
    socketpair(AF_UNIX, SOCK_STREAM, 0, l);

  // Like ProxyServer::HandleConnection: when relay() returns, both
  // sockets are closed, so the neighbours see EOF.
  auto hop = [&](int a, int b, size_t index) {
    relay(a, b, onion::layersForHop(index, keys));
    shutdown(a, SHUT_RDWR);
    shutdown(b, SHUT_RDWR);
  };

  std::vector<std::thread> threads;
  threads.emplace_back(hop, link[0][1], link[1][0], 0);
  threads.emplace_back(hop, link[2][1], link[3][0], 1);
  threads.emplace_back(hop, link[3][1], link[4][0], 2);

  Tap forwardTap, backwardTap;
  forwardTap.flipAt = flipForwardAt;
  threads.emplace_back([&] { forwardTap.run(link[1][1], link[2][0]); });
  threads.emplace_back([&] { backwardTap.run(link[2][0], link[1][1]); });

  ChainResult r;
  threads.emplace_back([&] {
    r.serverSaw = readAll(link[4][1]);
    writeAll(link[4][1], response);
    shutdown(link[4][1], SHUT_WR);
  });

  writeAll(link[0][0], request);
  shutdown(link[0][0], SHUT_WR);
  r.clientSaw = readAll(link[0][0]);

  for (auto &t : threads)
    t.join();
  for (auto &l : link) {
    close(l[0]);
    close(l[1]);
  }

  r.wireForward = forwardTap.seen;
  r.wireBackward = backwardTap.seen;
  return r;
}

static void encryptedChain() {
  const std::string request = "GET /about HTTP/1.1\r\nHost: localhost\r\n\r\n";
  const std::string response =
      "HTTP/1.1 200 OK\r\n\r\n<html>about page</html>" + pattern(50000);

  ChainResult r = runChain(request, response);
  CHECK(r.serverSaw == request);
  CHECK(r.clientSaw == response);

  // Between the entry and the middle hop, neither direction is readable.
  CHECK(!r.wireForward.empty() && !r.wireBackward.empty());
  CHECK(r.wireForward.find("GET") == std::string::npos);
  CHECK(r.wireForward.find("Host") == std::string::npos);
  CHECK(r.wireBackward.find("HTTP/1.1") == std::string::npos);
  CHECK(r.wireBackward.find("about page") == std::string::npos);
}

static void tamperedFrameStopsTheChain() {
  const std::string request = "GET / HTTP/1.1\r\n\r\n";
  // Byte 10 is inside the first frame's nonce (after the 4-byte length).
  ChainResult r = runChain(request, "HTTP/1.1 200 OK\r\n\r\nok", 10);
  CHECK(r.serverSaw.empty());
  CHECK(r.clientSaw.empty());
}

int main() {
  roundTrip(100, 100);
  // Larger than the proxy's 4096-byte buffer in each direction: the old
  // lock-step loop relayed one read of the reply, then waited for the
  // client to send again.
  roundTrip(10000, 200000);
  roundTrip(0, 5000);

  encryptedChain();
  tamperedFrameStopsTheChain();

  TEST_MAIN_END();
}
