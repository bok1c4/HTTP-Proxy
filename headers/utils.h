#ifndef UTILS_H
#define UTILS_H

#include <queue>
#include <unordered_set>

namespace utils {
// Range the hop ports are drawn from: every unprivileged port.
constexpr int MIN_PORT = 1024;
constexpr int MAX_PORT = 65535;

std::queue<int> generatePorts(int numHops,
                              const std::unordered_set<int> &reservedPorts);
void printPorts(std::queue<int> queue);

} // namespace utils

#endif

