// Unit tests for utils::generatePorts, which picks the listening port of
// every proxy hop.
#include "../headers/utils.h"
#include "check.h"

#include <queue>
#include <unordered_set>

static std::unordered_set<int> drain(std::queue<int> q) {
  std::unordered_set<int> out;
  while (!q.empty()) {
    out.insert(q.front());
    q.pop();
  }
  return out;
}

int main() {
  const std::unordered_set<int> reserved = {8080};

  for (int hops = 1; hops <= 5; ++hops) {
    for (int round = 0; round < 200; ++round) {
      std::queue<int> ports = utils::generatePorts(hops, reserved);

      // One port per hop, and no port twice.
      CHECK(static_cast<int>(ports.size()) == hops);
      std::unordered_set<int> unique = drain(ports);
      CHECK(static_cast<int>(unique.size()) == hops);

      // Never the HTTP server's port, and always a port a normal user can
      // bind: not 0, not below 1024.
      CHECK(unique.count(8080) == 0);
      for (int port : unique) {
        CHECK(port >= utils::MIN_PORT && port <= utils::MAX_PORT);
      }
    }
  }

  TEST_MAIN_END();
}
