/**
 * @file TestHarness.h
 * @brief A dependency-free unit-test harness (a few macros, nothing to install).
 */
#pragma once

#include <cmath>
#include <cstdio>
#include <vector>

namespace th {

struct TestCase {
  const char* name;
  void (*fn)();
};

inline std::vector<TestCase>& registry() {
  static std::vector<TestCase> r;
  return r;
}

struct Registrar {
  Registrar(const char* name, void (*fn)()) { registry().push_back(TestCase{name, fn}); }
};

inline int& failures() {
  static int f = 0;
  return f;
}

inline void fail(const char* file, int line, const char* what) {
  std::printf("    FAIL %s:%d: %s\n", file, line, what);
  ++failures();
}

inline int runAll() {
  int failedTests = 0;
  for (const auto& t : registry()) {
    const int before = failures();
    t.fn();
    const bool ok = failures() == before;
    std::printf("[%s] %s\n", ok ? " OK " : "FAIL", t.name);
    if (!ok) ++failedTests;
  }
  std::printf("\n%u tests, %d failed\n", static_cast<unsigned>(registry().size()), failedTests);
  return failedTests == 0 ? 0 : 1;
}

}  // namespace th

#define TEST(name)                                     \
  static void name();                                  \
  static th::Registrar registrar_##name(#name, &name); \
  static void name()

#define EXPECT_TRUE(cond)                           \
  do {                                              \
    if (!(cond)) th::fail(__FILE__, __LINE__, #cond); \
  } while (0)

#define EXPECT_FALSE(cond) EXPECT_TRUE(!(cond))

#define EXPECT_EQ(a, b)                                                          \
  do {                                                                           \
    if (!((a) == (b))) th::fail(__FILE__, __LINE__, #a " == " #b);               \
  } while (0)

#define EXPECT_NEAR(a, b, tol)                                                     \
  do {                                                                             \
    const double va_ = (a), vb_ = (b);                                             \
    if (std::fabs(va_ - vb_) > (tol)) {                                            \
      std::printf("    (%s = %.4f, expected %.4f +/- %.4f)\n", #a, va_, vb_, (double)(tol)); \
      th::fail(__FILE__, __LINE__, #a " ~= " #b);                                  \
    }                                                                              \
  } while (0)
