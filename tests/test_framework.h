#pragma once
// Tiny test framework: check macros, a summary, non-zero exit on failure.
// Written from scratch for this project (no external dependencies).

#include <iostream>
#include <sstream>
#include <string>

namespace tf {

template <class T>
concept Streamable = requires(std::ostream& os, const T& t) { os << t; };

inline int& checks() {
  static int n = 0;
  return n;
}
inline int& failures() {
  static int n = 0;
  return n;
}
inline std::string& currentTest() {
  static std::string name;
  return name;
}
inline std::string& currentSuite() {
  static std::string name;
  return name;
}

inline void record(bool ok, const char* file, int line, const std::string& expr,
                   const std::string& detail) {
  ++checks();
  if (ok) return;
  ++failures();
  std::cerr << "FAIL [" << currentTest() << "] " << file << ":" << line << ": CHECK(" << expr
            << ")\n";
  if (!detail.empty()) std::cerr << "       " << detail << "\n";
}

template <class A, class B>
void checkEq(const A& a, const B& b, const char* file, int line, const char* sa, const char* sb) {
  if (a == b) {
    record(true, file, line, "", "");
    return;
  }
  std::ostringstream detail;
  if constexpr (Streamable<A> && Streamable<B>) {
    detail << sa << " = " << a << ", " << sb << " = " << b;
  } else {
    detail << sa << " != " << sb << " (values not printable)";
  }
  record(false, file, line, "", detail.str());
}

inline int summary() {
  std::cout << currentSuite() << ": " << checks() << " checks, " << failures() << " failures\n";
  return failures() == 0 ? 0 : 1;
}

}  // namespace tf

#define CHECK(cond) tf::record(static_cast<bool>(cond), __FILE__, __LINE__, #cond, "")

#define CHECK_EQ(a, b) tf::checkEq((a), (b), __FILE__, __LINE__, #a, #b)

#define CHECK_MSG(cond, msg) tf::record(static_cast<bool>(cond), __FILE__, __LINE__, #cond, (msg))

#define RUN_TEST(fn)                             \
  do {                                           \
    tf::currentTest() = #fn;                     \
    int before = tf::failures();                 \
    fn();                                        \
    if (tf::failures() == before)                \
      std::cout << "ok   " << #fn << "\n";       \
  } while (0)
