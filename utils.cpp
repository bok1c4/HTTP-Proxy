#include "./headers/utils.h"
#include <iostream>
#include <queue>
#include <random>
#include <unordered_set>

namespace utils {
std::queue<int> generatePorts(int numHops,
                              const std::unordered_set<int> &reservedPorts) {
  std::unordered_set<int> usedPorts =
      reservedPorts; // Start with reserved ports
  std::queue<int> hopQueue;

  // Ports below 1024 need root to bind, and port 0 would make the kernel
  // pick a different port than the one the previous hop connects to.
  static std::mt19937 rng{std::random_device{}()};
  std::uniform_int_distribution<int> dist(MIN_PORT, MAX_PORT);

  while (static_cast<int>(hopQueue.size()) < numHops) {
    int port = dist(rng);

    if (usedPorts.find(port) == usedPorts.end()) { // Port is not in use
      usedPorts.insert(port);                      // Mark as used
      hopQueue.push(port);                         // Add to the queue
    }
  }

  return hopQueue;
}

void printPorts(std::queue<int> queue) {
  std::queue<int> tempQueue = queue;

  while (!tempQueue.empty()) {
    std::cout << tempQueue.front() << " ";
    tempQueue.pop();
  }

  std::cout << std::endl;
}

} // namespace utils

