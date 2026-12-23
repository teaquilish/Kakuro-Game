#include "core/combinations.h"

#include <algorithm>
#include <array>
#include <functional>

namespace kakuro {
namespace {

// table_[len][sum] for len 2..9, sum 0..kMaxSum. Built lazily, once.
constexpr int kMaxLen = 9;
constexpr int kMaxSum = 45;

struct Table {
  // byLen[len][sum]: all masks for that length and sum.
  std::array<std::vector<std::vector<uint16_t>>, kMaxLen + 1> byLen;

  Table() {
    for (int len = 2; len <= kMaxLen; ++len) byLen[len].resize(kMaxSum + 1);
    // Recursively build all subsets of digits 1..9 of each size.
    std::vector<int> digits;
    std::function<void(int)> rec = [&](int digit) {
      if (digit > 9) {
        int len = static_cast<int>(digits.size());
        if (len < 2) return;
        uint16_t mask = 0;
        int sum = 0;
        for (int d : digits) {
          mask |= static_cast<uint16_t>(1) << (d - 1);
          sum += d;
        }
        if (len <= kMaxLen && sum <= kMaxSum) byLen[len][sum].push_back(mask);
        return;
      }
      digits.push_back(digit);
      rec(digit + 1);
      digits.pop_back();
      rec(digit + 1);
    };
    rec(1);
    for (int len = 2; len <= kMaxLen; ++len) {
      for (int sum = 0; sum <= kMaxSum; ++sum) {
        // Sort masks for deterministic output (not required, but nice).
        std::sort(byLen[len][sum].begin(), byLen[len][sum].end());
      }
    }
  }
};

const Table& table() {
  static const Table t;
  return t;
}

}  // namespace

const std::vector<uint16_t>& combinationsFor(int sum, int len) {
  static const std::vector<uint16_t> empty;
  if (len < 2 || len > kMaxLen || sum < 0 || sum > kMaxSum) return empty;
  return table().byLen[len][sum];
}

bool combinationExists(int sum, int len) {
  return !combinationsFor(sum, len).empty();
}

uint16_t allowedDigitsForRun(int sum, int len, uint16_t used) {
  uint16_t allowed = 0;
  for (uint16_t mask : combinationsFor(sum, len)) {
    if ((mask & used) == used) allowed |= mask;
  }
  return allowed;
}

int maskPopcount(uint16_t mask) {
  int n = 0;
  while (mask) {
    mask = static_cast<uint16_t>(mask & (mask - 1));
    ++n;
  }
  return n;
}

int maskSum(uint16_t mask) {
  int sum = 0;
  for (int d = 1; d <= 9; ++d) {
    if (mask & (static_cast<uint16_t>(1) << (d - 1))) sum += d;
  }
  return sum;
}

std::vector<int> maskToDigits(uint16_t mask) {
  std::vector<int> digits;
  for (int d = 1; d <= 9; ++d) {
    if (mask & (static_cast<uint16_t>(1) << (d - 1))) digits.push_back(d);
  }
  return digits;
}

std::string maskToString(uint16_t mask) {
  std::string out;
  for (int d : maskToDigits(mask)) {
    if (!out.empty()) out += ",";
    out += std::to_string(d);
  }
  return out;
}

}  // namespace kakuro