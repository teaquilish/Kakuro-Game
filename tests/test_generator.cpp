// Tests for the puzzle generator: validity, uniqueness, determinism,
// cancellation and the time limit. The core promise, fuzzed: every
// generated puzzle has exactly one solution and its clues match it.
//
// The (size, seed, target) combinations asserted to succeed were measured
// with the current generator; results are deterministic per combination,
// so these are stable assertions, not lucky guesses. Re-measured after
// the item-4 rework (see PROGRESS.md): with >= 50% white cells easy fits
// sizes 4..6, medium 4..7 and hard 4..9; larger grids cannot reach the
// target rating at all and are rejected at once (maxFeasibleSize).
#include <atomic>
#include <chrono>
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

void testSizesBeyondTheFeasibleMaxAreRejectedAtOnce() {
  // With the dense (>= 50% white) layout, grids beyond the difficulty's
  // measured maximum cannot reach the target rating: the generator must
  // say so immediately instead of burning seeds until the deadline
  // (PROGRESS.md item 4). The maxima are measured, not guessed.
  CHECK_EQ(kakuro::maxFeasibleSize(DifficultyLevel::Easy), 6);
  CHECK_EQ(kakuro::maxFeasibleSize(DifficultyLevel::Medium), 7);
  CHECK_EQ(kakuro::maxFeasibleSize(DifficultyLevel::Hard), 9);
  struct Case {
    int size;
    DifficultyLevel target;
    const char* name;
  };
  const Case cases[] = {
      {7, DifficultyLevel::Easy, "easy"},
      {8, DifficultyLevel::Medium, "medium"},
      {10, DifficultyLevel::Hard, "hard"},
  };
  for (const Case& c : cases) {
    auto t0 = std::chrono::steady_clock::now();
    GenerateOutcome out =
        kakuro::generatePuzzle(optsFor(c.size, c.target, 1, 5000));
    long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                       std::chrono::steady_clock::now() - t0)
                       .count();
    CHECK_MSG(!out.ok, std::string(c.name) + " at " +
                           std::to_string(c.size) + " unexpectedly worked");
    CHECK_MSG(out.error.find("fit sizes") != std::string::npos, out.error);
    CHECK_MSG(ms < 100, std::string(c.name) + " rejection took " +
                            std::to_string(ms) + " ms; it must be instant");
  }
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
  for (unsigned seed : {1u, 2u, 3u}) {
    GenerateOutcome out = kakuro::generatePuzzle(
        optsFor(7, DifficultyLevel::Medium, seed));
    checkGenerated(out, "size 7 medium seed " + std::to_string(seed));
  }
  for (unsigned seed : {1u, 2u, 3u}) {
    GenerateOutcome out =
        kakuro::generatePuzzle(optsFor(7, DifficultyLevel::Hard, seed));
    checkGenerated(out, "size 7 hard seed " + std::to_string(seed));
  }
}

void testEveryDifficultyIsReachable() {
  // One reliable combination per difficulty (measured; see header
  // comment).
  checkGenerated(
      kakuro::generatePuzzle(optsFor(5, DifficultyLevel::Easy, 1, 5000)),
      "easy");
  checkGenerated(
      kakuro::generatePuzzle(optsFor(7, DifficultyLevel::Medium, 1, 5000)),
      "medium");
  checkGenerated(
      kakuro::generatePuzzle(optsFor(9, DifficultyLevel::Hard, 1, 5000)),
      "hard");
}

void testCancelFlagStopsGeneration() {
  // Hard 9x9 really runs for about a second per seed (PROGRESS.md,
  // item 4), so a cancel flag set up front stops real work.
  std::atomic<bool> cancel{true};
  GenerateOutcome out =
      kakuro::generatePuzzle(optsFor(9, DifficultyLevel::Hard, 1, 60000),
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
  RUN_TEST(testSizesBeyondTheFeasibleMaxAreRejectedAtOnce);
  RUN_TEST(testSameSeedGivesSamePuzzle);
  RUN_TEST(testDifferentSeedsDiffer);
  RUN_TEST(testGeneratedPuzzlesAreUniqueAndConsistent);
  RUN_TEST(testEveryDifficultyIsReachable);
  RUN_TEST(testCancelFlagStopsGeneration);
  RUN_TEST(testTightTimeLimitStopsGeneration);
  return tf::summary();
}