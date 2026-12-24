#pragma once
// Internal helpers of the puzzle generator: the growth walk that turns
// the smallest unique Kakuro into a dense, unique puzzle. Not part of
// the public core API; only generator.cpp uses it.

#include <functional>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "core/board.h"

namespace kakuro {

struct GrowResult {
  bool ok = false;
  int share = 0;           // final white share of the inner cells, in %
  int shareAfterGrow = 0;  // share before the border pass, in %
  int solves = 0;          // uniqueness solves spent
  std::string error;       // why it failed, when !ok
};

// Grows one unique puzzle with at least `targetShare` percent white inner
// cells (row 0 / column 0 excluded). It starts from the smallest unique
// Kakuro (a 2x2 block) and repeatedly adds a single cell, a domino or a
// 2x2 block next to the existing white cells, keeps every run at 2..5
// cells and re-solves after every addition, so the solution stays unique
// by construction. `biasLevel` controls the sums of the completed runs:
// 0 leaves them free, k >= 1 prefers sums with at most k digit
// combinations, which keeps dense puzzles solvable by hand. A directed
// border pass then puts white cells in the first and last playable row
// and column. `stopped` is polled between placements; when it returns
// true the walk stops early and the result reports how far it got.
// `solutionOut` receives the fill, which is the unique solution.
GrowResult growPuzzle(std::mt19937& rng, int n, int targetShare,
                      int biasLevel, const std::function<bool()>& stopped,
                      Board* boardOut, std::optional<Board>* solutionOut);

}  // namespace kakuro