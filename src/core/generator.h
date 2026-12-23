#pragma once
// The puzzle generator, written from scratch for this project:
//  1. build a random 180-degree-symmetric black/white pattern in which
//     every run has 2..9 cells and all white cells are connected;
//  2. fill it with random digits (no digit twice in a run) by randomized
//     backtracking and compute the clues from the fill;
//  3. keep the puzzle only if the solver says the solution is unique; on
//     several solutions, change cells where the solutions differ and retry;
//  4. rate difficulty with the logic engine and retry until the requested
//     difficulty is reached.
// A seed makes results reproducible; a time limit and an optional cancel
// flag make generation never hang and always stoppable.

#include <atomic>
#include <optional>
#include <string>

#include "core/analyzer.h"
#include "core/board.h"

namespace kakuro {

// Smallest and largest grid side the generator accepts.
inline constexpr int kMinGenSize = 4;
inline constexpr int kMaxGenSize = 16;

struct GenerateOptions {
  int size = 9;                  // square grid side, kMinGenSize..kMaxGenSize
  unsigned int seed = 1;         // same seed and size give the same puzzle
  long long timeLimitMs = 3000;  // hard cap on the whole generation
  DifficultyLevel target = DifficultyLevel::Easy;
};

struct GenerateOutcome {
  bool ok = false;
  std::string error;      // set when ok is false
  bool cancelled = false; // set when a cancel flag stopped the work
  Board puzzle;           // clues only, when ok
  std::optional<Board> solution;  // the unique solution, when ok
  PuzzleAnalysis analysis;        // of the generated puzzle, when ok
  int attempts = 0;       // mutate/round count used (shown as progress)
};

// Generates one puzzle. Never throws; honours *cancel and the time limit.
GenerateOutcome generatePuzzle(const GenerateOptions& opts,
                               const std::atomic<bool>* cancel = nullptr);

}  // namespace kakuro
