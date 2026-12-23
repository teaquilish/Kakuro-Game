#pragma once
// Kakuro rules: run validation, completed-puzzle detection.
// The rules live here in C++ only; the web page never re-implements them.

#include <cstdint>
#include <string>
#include <vector>

#include "core/board.h"

namespace kakuro {

enum class RunStatus : uint8_t {
  Empty,        // no digits entered yet
  Partial,      // some digits entered, nothing wrong so far
  Complete,     // all cells filled, sum matches, no duplicates
  Duplicate,    // the same digit twice in one run
  SumTooLarge,  // entered digits already add up to more than the clue
  WrongSum,     // all cells filled but the sum does not match the clue
};

inline bool runStatusIsBad(RunStatus s) {
  return s == RunStatus::Duplicate || s == RunStatus::SumTooLarge ||
         s == RunStatus::WrongSum;
}

// Status of a run given the digits currently entered on the board.
RunStatus runStatus(const Board& board, const Run& run);
RunStatus runStatus(const Board& board, int runIndex);

// Statuses of all runs, in board.runs() order.
std::vector<RunStatus> allRunStatuses(const Board& board);

// True when every white cell holds a digit and every run is Complete.
bool puzzleComplete(const Board& board);

// Flat indices of white cells that belong to a run with a bad status
// (duplicate, sum too large, wrong sum). Used to mark cells in red.
std::vector<int> flaggedCells(const Board& board);

// Plain-language explanation of a bad run status ("two 4s in the 12-across
// run"), for the page to show next to the red flag. Empty for statuses
// that are not bad.
std::string runExplanation(const Board& board, const Run& run,
                           RunStatus status);

}  // namespace kakuro