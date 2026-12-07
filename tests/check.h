// Minimal test helper: no framework, so the tests build with the same
// compiler and flags as the program.
#ifndef TESTS_CHECK_H
#define TESTS_CHECK_H

#include <iostream>

static int g_failures = 0;

#define CHECK(cond)                                                            \
  do {                                                                         \
    if (!(cond)) {                                                             \
      std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK failed: " #cond     \
                << std::endl;                                                  \
      ++g_failures;                                                            \
    }                                                                          \
  } while (0)

#define TEST_MAIN_END()                                                        \
  do {                                                                         \
    if (g_failures == 0) {                                                     \
      std::cout << "all checks passed" << std::endl;                           \
      return 0;                                                                \
    }                                                                          \
    std::cerr << g_failures << " check(s) failed" << std::endl;                \
    return 1;                                                                  \
  } while (0)

#endif
