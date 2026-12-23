#pragma once
// Backtracking solver for Kakuro. Narrows candidates with precomputed
// combination masks, then searches the cell with the fewest candidates
// (MRV). Stops as soon as two solutions are found.

#include <optional>

#include "core/board.h"

namespace kakuro {

enum class SolveResult {
  None,     // no solution exists (entered digits may already break a rule)
  Unique,   // exactly one solution
  Multiple, // at least two solutions
  Limit,    // search limit reached; solvability is unknown. Never "Unique".
};

struct SolveOutcome {
  SolveResult result = SolveResult::None;
  std::optional<Board> solution;   // first solution found, if any
  std::optional<Board> second;     // a different solution, when Multiple
  long long nodes = 0;             // search nodes visited
};

// Solves the board as-is: already entered digits stay fixed.
// If the entered digits break a rule, the result is None.
// `nodeLimit` caps the search; exceeding it yields Limit, never Unique.
SolveOutcome solveBoard(const Board& board, long long nodeLimit = 1000000);

// Convenience for a puzzle with no digits entered.
inline SolveOutcome solvePuzzle(const Board& puzzle, long long nodeLimit = 1000000) {
  return solveBoard(puzzle, nodeLimit);
}

}  // namespace kakuro