#pragma once
// The puzzle generator, written from scratch for this project:
//  1. grow a unique puzzle out of the smallest unique Kakuro (a 2x2
//     block): repeatedly add a single cell, a domino or a 2x2 block next
//     to the existing white cells and re-solve after every addition, so
//     the solution stays unique by construction;
//  2. keep every run at 2..5 cells, the white share of the inner cells
//     (row 0 / column 0 excluded) at >= 50%, and finish with white cells
//     in the first and last playable row and column;
//  3. rate difficulty with the logic engine and grow again until the
//     requested difficulty is reached.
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

// Largest grid side at which the generator can still deliver the target
// difficulty with the dense (>= 50% white) layout: easy 6, medium 7,
// hard 9. Above that the density forces techniques beyond the target's
// rating, so generatePuzzle rejects the combination right away — another
// seed cannot fix it. Measured in PROGRESS.md, item 4.
int maxFeasibleSize(DifficultyLevel target);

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
