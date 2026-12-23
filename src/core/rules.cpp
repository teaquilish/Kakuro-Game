#include "core/rules.h"

#include <algorithm>

namespace kakuro {

RunStatus runStatus(const Board& board, const Run& run) {
  uint16_t seen = 0;
  int sum = 0;
  int filled = 0;
  for (int idx : run.cells) {
    int d = board.cell(board.rowOf(idx), board.colOf(idx)).digit;
    if (d == 0) continue;
    ++filled;
    uint16_t bit = static_cast<uint16_t>(1) << (d - 1);
    if (seen & bit) return RunStatus::Duplicate;
    seen |= bit;
    sum += d;
  }
  if (sum > run.sum) return RunStatus::SumTooLarge;
  if (filled == 0) return RunStatus::Empty;
  if (filled == static_cast<int>(run.cells.size())) {
    return sum == run.sum ? RunStatus::Complete : RunStatus::WrongSum;
  }
  return RunStatus::Partial;
}

RunStatus runStatus(const Board& board, int runIndex) {
  return runStatus(board, board.runs()[static_cast<size_t>(runIndex)]);
}

std::vector<RunStatus> allRunStatuses(const Board& board) {
  std::vector<RunStatus> statuses;
  statuses.reserve(board.runs().size());
  for (const Run& run : board.runs()) statuses.push_back(runStatus(board, run));
  return statuses;
}

bool puzzleComplete(const Board& board) {
  if (board.whiteCellCount() == 0) return false;
  for (const Cell& cell : board.cells()) {
    if (cell.kind == CellKind::White && cell.digit == 0) return false;
  }
  for (const Run& run : board.runs()) {
    if (runStatus(board, run) != RunStatus::Complete) return false;
  }
  return true;
}

std::vector<int> flaggedCells(const Board& board) {
  std::vector<int> flagged;
  for (const Run& run : board.runs()) {
    if (!runStatusIsBad(runStatus(board, run))) continue;
    for (int idx : run.cells) {
      if (std::find(flagged.begin(), flagged.end(), idx) == flagged.end()) {
        flagged.push_back(idx);
      }
    }
  }
  return flagged;
}

}  // namespace kakuro