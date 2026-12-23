#pragma once
// Digit combinations for Kakuro runs, precomputed as 9-bit masks.
// Bit (d-1) of a mask set means digit d (1..9) is part of the combination.
// Everything here is computed by this project from scratch.

#include <cstdint>
#include <string>
#include <vector>

namespace kakuro {

// Smallest and largest sums possible for a run of `len` cells.
inline constexpr int minSumFor(int len) { return len * (len + 1) / 2; }
inline constexpr int maxSumFor(int len) { return len * (19 - len) / 2; }

// All combinations of `len` distinct digits from 1..9 that sum to `sum`.
// Empty vector when no combination exists (e.g. sum=2, len=2).
// The table is built once on first use and is read-only afterwards.
const std::vector<uint16_t>& combinationsFor(int sum, int len);

// True when at least one combination exists for (sum, len).
bool combinationExists(int sum, int len);

// Union of all digits that can still complete a run: for every combination
// mask m that contains `used` (all bits of used set) and sums to `sum`,
// the bits of m. Note: digits in `used` are included in the result;
// callers that compute candidates for empty cells must remove them.
uint16_t allowedDigitsForRun(int sum, int len, uint16_t used);

// --- mask helpers ---
int maskPopcount(uint16_t mask);
int maskSum(uint16_t mask);                       // sum of the digits in mask
std::vector<int> maskToDigits(uint16_t mask);     // ascending, e.g. {6,8,9}
std::string maskToString(uint16_t mask);          // "6,8,9"

}  // namespace kakuro