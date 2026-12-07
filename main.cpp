#include "./headers/http_server.h"
#include "./headers/http_sockets.h"
#include "./headers/onion.h"
#include "./headers/proxy_server.h"
#include "./headers/utils.h"
#include <iostream>
#include <limits>
#include <memory>
#include <ostream>
#include <queue>
#include <stdexcept>
#include <thread>
#include <unordered_set>
#include <vector>

int main() {
  try {
    HttpServer http_server;
    HttpSocket sockets;

    int numHops = 0;

    std::cout << "Enter number of proxy hopping you want (1-5): " << std::endl;
    while (!(std::cin >> numHops) || numHops < 1 || numHops > 5) {
      std::cout
          << "Invalid input. Please enter a number of hops between 1 and 5: ";
      std::cin.clear();
      std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    }

    std::cout << "You entered: " << numHops << std::endl;

    std::unordered_set<int> reservedPorts = {8080};
    std::queue<int> ports = utils::generatePorts(numHops, reservedPorts);
    utils::printPorts(ports);

    // Open every listening socket before starting any thread. If a bind
    // fails (a port already in use), the exception reaches the catch below
    // with no thread running; a joinable std::thread being destroyed during
    // unwinding would call std::terminate instead.
    int server_socket = sockets.createServerSocket();

    // One pair of keys per hop. All hops are threads of this process, so
    // the entry gets the later hops' keys in memory; there is no key
    // exchange over the network.
    std::vector<onion::HopKeys> keys;
    for (int i = 0; i < numHops; ++i) {
      keys.push_back(onion::generateHopKeys());
    }

    std::vector<std::unique_ptr<ProxyServer>> proxyServers;
    while (!ports.empty()) {
      int current_port = ports.front();
      ports.pop();

      auto proxy_server = std::make_unique<ProxyServer>();

      proxy_server->setProxyPort(current_port);
      proxy_server->setSocket(
          sockets.createProxySocket("127.0.0.1", current_port));

      // Each hop forwards to the next hop; the last one to the HTTP server.
      proxy_server->setPointToIp("127.0.0.1");
      proxy_server->setPointToPort(ports.empty() ? 8080 : ports.front());
      proxy_server->setLayers(onion::layersForHop(proxyServers.size(), keys));

      proxyServers.push_back(std::move(proxy_server));
    }

    std::thread httpThread([&]() { http_server.runServer(server_socket); });

    std::vector<std::thread> proxyThreads;
    for (auto &server : proxyServers) {
      ProxyServer *hop = server.get();
      proxyThreads.emplace_back([hop]() { hop->Start(); });
    }

    for (auto &t : proxyThreads) {
      t.join();
    }

    httpThread.join();
  } catch (const std::runtime_error &e) {
    std::cerr << "Error: " << e.what() << std::endl;
    return EXIT_FAILURE;
  }

  return 0;
}
