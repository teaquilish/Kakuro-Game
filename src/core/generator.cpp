#include "core/generator.h"

#include <chrono>
#include <random>
#include <string>

#include "core/analyzer.h"
#include "core/generator_pattern.h"

namespace kakuro {
namespace {

using Clock = std::chrono::steady_clock;

// White-share targets per difficulty, in percent of the inner cells:
// easy grows minimally, hard grows dense. Tuned by the measurements in
// PROGRESS.md (item 3).
int shareTargetFor(DifficultyLevel target) {
  switch (target) {
    case DifficultyLevel::Easy:
      return 50;
    case DifficultyLevel::Medium:
      return 56;
    case DifficultyLevel::Hard:
      return 66;
  }
  return 55;
}

// Bias level per difficulty (tuned by the measurements in PROGRESS.md,
// item 4): easy and medium prefer hand-solvable sums, hard leaves them
// free so the logic engine has to reach for techniques 4 and 5.
int biasLevelFor(DifficultyLevel target) {
  switch (target) {
    case DifficultyLevel::Easy:
      return 2;
    case DifficultyLevel::Medium:
      return 1;
    case DifficultyLevel::Hard:
      return 0;
  }
  return 1;
}

}  // namespace

int maxFeasibleSize(DifficultyLevel target) {
  switch (target) {
    case DifficultyLevel::Easy:
      return 6;
    case DifficultyLevel::Medium:
      return 7;
    case DifficultyLevel::Hard:
      return 9;
  }
  return 9;
}

GenerateOutcome generatePuzzle(const GenerateOptions& opts,
                               const std::atomic<bool>* cancel) {
  GenerateOutcome outcome;
  if (opts.size < kMinGenSize || opts.size > kMaxGenSize) {
    outcome.error = "size must be between " + std::to_string(kMinGenSize) +
                    " and " + std::to_string(kMaxGenSize);
    return outcome;
  }
  // Density has a ceiling per difficulty: with >= 50% white cells and
  // runs of 2..5, grids larger than maxFeasibleSize(target) force
  // techniques beyond the target's rating (measured in PROGRESS.md,
  // item 4), so the combination is rejected right away — no seed can
  // fix it and retrying would only burn time.
  const int maxSize = maxFeasibleSize(opts.target);
  if (opts.size > maxSize) {
    outcome.error =
        std::string(difficultyName(opts.target)) +
        " puzzles with >=50% white cells fit sizes " +
        std::to_string(kMinGenSize) + ".." + std::to_string(maxSize) +
        "; pick a smaller grid or another difficulty";
    return outcome;
  }
  const int n = opts.size;
  std::mt19937 rng(opts.seed);
  const auto t0 = Clock::now();
  auto stopped = [&]() {
    if (cancel != nullptr && cancel->load()) {
      outcome.cancelled = true;
      return true;
    }
    long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        Clock::now() - t0)
                        .count();
    return ms > opts.timeLimitMs;
  };

  // Bias level per difficulty (tuned by the measurements in PROGRESS.md,
  // item 4): easy and medium prefer hand-solvable sums, hard leaves them
  // free so the logic engine has to reach for techniques 4 and 5.
  const int biasLevel = biasLevelFor(opts.target);
  const int baseShare = shareTargetFor(opts.target);

  for (int attempt = 0; attempt < 50 && !stopped(); ++attempt) {
    outcome.attempts = attempt + 1;
    // Jitter the share target so retries grow different shapes.
    int share = baseShare + (attempt % 3) * 3;
    Board board;
    std::optional<Board> solution;
    GrowResult grown =
        growPuzzle(rng, n, share, biasLevel, stopped, &board, &solution);
    if (stopped()) {
      outcome.error = outcome.cancelled
                          ? "generation cancelled"
                          : "generation stopped at the time limit";
      return outcome;
    }
    if (!grown.ok) continue;  // grow again, the rng stream has moved on
    PuzzleAnalysis analysis = analyzePuzzle(board);
    // Every accepted puzzle must be solvable by the logic engine from
    // start to finish (item 4 of the review); a stuck engine is not a
    // difficulty, it is a bug.
    if (!analysis.needsSearch && analysis.difficulty == opts.target) {
      outcome.ok = true;
      outcome.puzzle = std::move(board);
      outcome.solution = std::move(solution);
      outcome.analysis = analysis;
      return outcome;
    }
    // Unique and dense, but the wrong difficulty: grow another one.
  }
  outcome.error = outcome.cancelled
                      ? "generation cancelled"
                      : "no puzzle of the wanted difficulty in time";
  return outcome;
}

}  // namespace kakuro