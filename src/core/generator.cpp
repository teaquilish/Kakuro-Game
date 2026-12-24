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

}  // namespace

GenerateOutcome generatePuzzle(const GenerateOptions& opts,
                               const std::atomic<bool>* cancel) {
  GenerateOutcome outcome;
  if (opts.size < kMinGenSize || opts.size > kMaxGenSize) {
    outcome.error = "size must be between " + std::to_string(kMinGenSize) +
                    " and " + std::to_string(kMaxGenSize);
    return outcome;
  }
  // An easy puzzle must be finished by the logic engine in at most 15
  // forced steps, and every white cell is one step. With >= 50% white
  // cells that caps the grid: a 7x7 already forces at least 18 steps.
  if (opts.target == DifficultyLevel::Easy && opts.size > 6) {
    outcome.error =
        "easy puzzles with >=50% white cells fit sizes " +
        std::to_string(kMinGenSize) + "..6; pick a smaller size or medium/hard";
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

  // Hard puzzles may need the logic engine to get stuck (that is what
  // makes them hard); easy and medium stay hand-solvable, so their fills
  // prefer few-combination sums.
  const bool biased = opts.target != DifficultyLevel::Hard;
  const int baseShare = shareTargetFor(opts.target);

  for (int attempt = 0; attempt < 50 && !stopped(); ++attempt) {
    outcome.attempts = attempt + 1;
    // Jitter the share target so retries grow different shapes.
    int share = baseShare + (attempt % 3) * 3;
    Board board;
    std::optional<Board> solution;
    GrowResult grown =
        growPuzzle(rng, n, share, biased, stopped, &board, &solution);
    if (stopped()) {
      outcome.error = outcome.cancelled
                          ? "generation cancelled"
                          : "generation stopped at the time limit";
      return outcome;
    }
    if (!grown.ok) continue;  // grow again, the rng stream has moved on
    PuzzleAnalysis analysis = analyzePuzzle(board);
    if (analysis.difficulty == opts.target) {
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