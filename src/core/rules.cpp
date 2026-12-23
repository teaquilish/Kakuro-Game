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

std::string runExplanation(const Board& board, const Run& run,
                           RunStatus status) {
  const std::string dir = run.horizontal ? "across" : "down";
  const std::string clue = std::to_string(run.sum) + "-" + dir;
  int sum = 0;
  uint16_t seen = 0;
  for (int idx : run.cells) {
    int d = board.cell(board.rowOf(idx), board.colOf(idx)).digit;
    if (d == 0) continue;
    uint16_t bit = static_cast<uint16_t>(1) << (d - 1);
    if (status == RunStatus::Duplicate && (seen & bit)) {
      return "Two " + std::to_string(d) + "s in the " + clue +
             " run; a digit can appear only once.";
    }
    seen |= bit;
    sum += d;
  }
  if (status == RunStatus::SumTooLarge) {
    return "The entered digits of the " + clue + " run already add up to " +
           std::to_string(sum) + ", more than the clue.";
  }
  if (status == RunStatus::WrongSum) {
    return "The " + clue + " run adds up to " + std::to_string(sum) +
           ", but the clue is " + std::to_string(run.sum) + ".";
  }
  return "";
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