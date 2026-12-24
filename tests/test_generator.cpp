// Tests for the puzzle generator: validity, uniqueness, determinism,
// cancellation and the time limit. The core promise, fuzzed: every
// generated puzzle has exactly one solution and its clues match it.
//
// The (size, seed, target) combinations asserted to succeed were measured
// with the current generator; results are deterministic per combination,
// so these are stable assertions, not lucky guesses. Re-measured after
// the item-3 growth rework (see PROGRESS.md): with >= 50% white cells an
// easy puzzle fits sizes 4..6 (the logic engine forces one step per white
// cell and easy allows at most 15), medium fits sizes 6..8 and hard is
// reachable at every size.
#include <atomic>
#include <string>

#include "core/board.h"
#include "core/generator.h"
#include "core/parser.h"
#include "core/solver.h"
#include "test_framework.h"

using kakuro::Board;
using kakuro::DifficultyLevel;
using kakuro::GenerateOptions;
using kakuro::GenerateOutcome;

namespace {

constexpr long long kFastLimitMs = 3000;

GenerateOptions optsFor(int size, DifficultyLevel target, unsigned seed,
                        long long timeLimitMs = kFastLimitMs) {
  GenerateOptions opts;
  opts.size = size;
  opts.target = target;
  opts.seed = seed;
  opts.timeLimitMs = timeLimitMs;
  return opts;
}

// True when `solution` fills every run of `puzzle` with distinct digits
// whose sums equal the clues, and the two boards agree on all cells.
bool solutionMatchesPuzzle(const Board& puzzle, const Board& solution) {
  if (puzzle.rows() != solution.rows() || puzzle.cols() != solution.cols())
    return false;
  for (const auto& run : puzzle.runs()) {
    int sum = 0;
    uint16_t seen = 0;
    for (int idx : run.cells) {
      int d = solution.cells()[static_cast<size_t>(idx)].digit;
      if (d < 1 || d > 9) return false;
      uint16_t bit = static_cast<uint16_t>(1u << (d - 1));
      if (seen & bit) return false;
      seen = static_cast<uint16_t>(seen | bit);
      sum += d;
    }
    if (sum != run.sum) return false;
  }
  for (size_t i = 0; i < puzzle.cells().size(); ++i) {
    const kakuro::Cell& p = puzzle.cells()[i];
    const kakuro::Cell& s = solution.cells()[i];
    if (p.kind != s.kind) return false;
    if (p.clueAcross != s.clueAcross || p.clueDown != s.clueDown) return false;
  }
  return true;
}

// Full acceptance check for one generated puzzle: it parses, it is unique,
// the solution matches the clues, and the text round-trips.
void checkGenerated(const GenerateOutcome& out, const std::string& what) {
  CHECK_MSG(out.ok, what + ": " + out.error);
  if (!out.ok) return;
  CHECK(out.solution.has_value());
  if (!out.solution.has_value()) return;
  CHECK_MSG(solutionMatchesPuzzle(out.puzzle, *out.solution),
            what + ": solution does not match the clues");
  auto sol = kakuro::solvePuzzle(out.puzzle);
  CHECK_MSG(sol.result == kakuro::SolveResult::Unique,
            what + ": solver says not unique");
  std::string text = kakuro::boardToText(out.puzzle);
  std::string err;
  auto reparsed = kakuro::parsePuzzleText(text, &err);
  CHECK_MSG(reparsed.has_value(), what + ": reparse failed: " + err);
  if (reparsed.has_value()) {
    CHECK_EQ(kakuro::boardToText(*reparsed), text);
  }
}

void testOutOfRangeSizeIsRejected() {
  GenerateOutcome small =
      kakuro::generatePuzzle(optsFor(3, DifficultyLevel::Easy, 1));
  CHECK(!small.ok);
  CHECK(!small.error.empty());
  GenerateOutcome big =
      kakuro::generatePuzzle(optsFor(17, DifficultyLevel::Easy, 1));
  CHECK(!big.ok);
  CHECK(!big.error.empty());
}

void testSameSeedGivesSamePuzzle() {
  GenerateOutcome a =
      kakuro::generatePuzzle(optsFor(6, DifficultyLevel::Easy, 2));
  GenerateOutcome b =
      kakuro::generatePuzzle(optsFor(6, DifficultyLevel::Easy, 2));
  checkGenerated(a, "seed 2, run a");
  checkGenerated(b, "seed 2, run b");
  if (!a.ok || !b.ok) return;
  CHECK_EQ(kakuro::boardToText(a.puzzle), kakuro::boardToText(b.puzzle));
}

void testDifferentSeedsDiffer() {
  GenerateOutcome a =
      kakuro::generatePuzzle(optsFor(6, DifficultyLevel::Easy, 2));
  GenerateOutcome b =
      kakuro::generatePuzzle(optsFor(6, DifficultyLevel::Easy, 3));
  checkGenerated(a, "seed 2");
  checkGenerated(b, "seed 3");
  if (!a.ok || !b.ok) return;
  CHECK(kakuro::boardToText(a.puzzle) != kakuro::boardToText(b.puzzle));
}

void testGeneratedPuzzlesAreUniqueAndConsistent() {
  // Small and mid sizes across seeds and difficulties; every result is
  // fully checked. (The size/seed combinations were measured; see header
  // comment.)
  for (int size : {4, 5, 6}) {
    for (unsigned seed = 1; seed <= 3; ++seed) {
      GenerateOutcome out = kakuro::generatePuzzle(
          optsFor(size, DifficultyLevel::Easy, seed));
      checkGenerated(out, "size " + std::to_string(size) + " seed " +
                              std::to_string(seed));
    }
  }
  for (unsigned seed : {1u, 3u, 4u}) {
    GenerateOutcome out = kakuro::generatePuzzle(
        optsFor(7, DifficultyLevel::Medium, seed));
    checkGenerated(out, "size 7 medium seed " + std::to_string(seed));
  }
  for (unsigned seed : {1u, 2u, 3u}) {
    GenerateOutcome out =
        kakuro::generatePuzzle(optsFor(9, DifficultyLevel::Hard, seed));
    checkGenerated(out, "size 9 hard seed " + std::to_string(seed));
  }
}

void testEveryDifficultyIsReachable() {
  // One reliable combination per difficulty (measured; see header
  // comment).
  checkGenerated(
      kakuro::generatePuzzle(optsFor(5, DifficultyLevel::Easy, 1, 5000)),
      "easy");
  checkGenerated(
      kakuro::generatePuzzle(optsFor(6, DifficultyLevel::Medium, 1, 5000)),
      "medium");
  checkGenerated(
      kakuro::generatePuzzle(optsFor(9, DifficultyLevel::Hard, 1, 5000)),
      "hard");
}

void testCancelFlagStopsGeneration() {
  std::atomic<bool> cancel{true};
  GenerateOutcome out =
      kakuro::generatePuzzle(optsFor(12, DifficultyLevel::Hard, 1, 60000),
                             &cancel);
  CHECK(!out.ok);
  CHECK(out.cancelled);
}

void testTightTimeLimitStopsGeneration() {
  // A 1 ms budget cannot finish a 16x16 hard puzzle.
  GenerateOutcome out =
      kakuro::generatePuzzle(optsFor(16, DifficultyLevel::Hard, 1, 1));
  CHECK(!out.ok);
  CHECK(!out.cancelled);
}

}  // namespace

int main() {
  tf::currentSuite() = "generator tests";
  RUN_TEST(testOutOfRangeSizeIsRejected);
  RUN_TEST(testSameSeedGivesSamePuzzle);
  RUN_TEST(testDifferentSeedsDiffer);
  RUN_TEST(testGeneratedPuzzlesAreUniqueAndConsistent);
  RUN_TEST(testEveryDifficultyIsReachable);
  RUN_TEST(testCancelFlagStopsGeneration);
  RUN_TEST(testTightTimeLimitStopsGeneration);
  return tf::summary();
}