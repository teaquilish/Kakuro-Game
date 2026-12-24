#include "core/assist.h"

#include <cctype>

#include "core/combinations.h"

namespace kakuro {

const char* assistModeName(AssistMode mode) {
  switch (mode) {
    case AssistMode::Notes: return "Notes";
    case AssistMode::Lazy: return "Lazy";
    case AssistMode::Classic: break;
  }
  return "Classic";
}

bool parseAssistMode(const std::string& name, AssistMode* out) {
  if (!out) return false;
  std::string lower;
  lower.reserve(name.size());
  for (char ch : name) lower.push_back(char(std::tolower(static_cast<unsigned char>(ch))));
  if (lower == "classic") { *out = AssistMode::Classic; return true; }
  if (lower == "notes") { *out = AssistMode::Notes; return true; }
  if (lower == "lazy") { *out = AssistMode::Lazy; return true; }
  return false;
}

namespace {

// The digits that can still complete one run, for its empty cells: every
// combination mask that contains the digits already in the run, minus
// those digits. Zero when the run is already broken (duplicate digit or
// an impossible sum), so a broken run never forces anything.
uint16_t emptyCellCandidates(const Board& board, const Run& run) {
  uint16_t used = 0;
  int filled = 0;
  for (int idx : run.cells) {
    int d = board.cells()[static_cast<size_t>(idx)].digit;
    if (d > 0) {
      used = static_cast<uint16_t>(used | (1u << (d - 1)));
      ++filled;
    }
  }
  if (maskPopcount(used) != filled) return 0;  // a digit twice in one run
  if (maskSum(used) > run.sum) return 0;       // already over the clue
  const uint16_t allowed = allowedDigitsForRun(run.sum,
      static_cast<int>(run.cells.size()), used);
  return static_cast<uint16_t>(allowed & ~used);
}

int lowestBitDigit(uint16_t mask) {
  for (int d = 1; d <= 9; ++d) {
    if ((mask & static_cast<uint16_t>(1u << (d - 1))) != 0) return d;
  }
  return 0;
}

bool runThrough(const Run& run, int cellIdx) {
  for (int idx : run.cells) {
    if (idx == cellIdx) return true;
  }
  return false;
}

// The digits that could go in one empty white cell: the intersection of
// what its across run and its down run still allow — the same reading
// the logic engine gives ("one candidate left in its runs"). A broken
// run allows nothing, so a cell next to one is never forced or noted.
uint16_t cellCandidates(const Board& board, int idx) {
  const int r = board.rowOf(idx);
  const int c = board.colOf(idx);
  const int ar = board.acrossRunOf(r, c);
  const int dr = board.downRunOf(r, c);
  if (ar < 0 || dr < 0) return 0;  // malformed board: play it safe
  const uint16_t ca =
      emptyCellCandidates(board, board.runs()[static_cast<size_t>(ar)]);
  const uint16_t cd =
      emptyCellCandidates(board, board.runs()[static_cast<size_t>(dr)]);
  return static_cast<uint16_t>(ca & cd);
}

// The empty cells the typed digit can affect: those of the runs through
// it, minus the cell itself (it just received its digit). No other
// cell's candidates change, so no other cell can be forced.
std::vector<bool> affectedCells(const Board& board, int cellIdx) {
  std::vector<bool> affected(board.cells().size(), false);
  for (const Run& run : board.runs()) {
    if (!runThrough(run, cellIdx)) continue;
    for (int idx : run.cells) {
      if (idx != cellIdx && board.cells()[static_cast<size_t>(idx)].digit == 0) {
        affected[static_cast<size_t>(idx)] = true;
      }
    }
  }
  return affected;
}

}  // namespace

std::vector<ForcedFill> forcedFillsAfter(const Board& board, int cellIdx) {
  std::vector<ForcedFill> out;
  const int n = static_cast<int>(board.cells().size());
  if (cellIdx < 0 || cellIdx >= n) return out;
  if (board.cells()[static_cast<size_t>(cellIdx)].kind != CellKind::White) {
    return out;
  }
  const std::vector<bool> affected = affectedCells(board, cellIdx);
  // A cell is forced when exactly one digit can complete all of its
  // runs. One level only: the fills never look at each other (no chain
  // reactions), and the hidden solution is never consulted.
  for (int idx = 0; idx < n; ++idx) {
    if (!affected[static_cast<size_t>(idx)]) continue;
    const uint16_t cand = cellCandidates(board, idx);
    if (maskPopcount(cand) != 1) continue;  // still a choice to make
    out.push_back(ForcedFill{idx, lowestBitDigit(cand)});
  }
  return out;
}

std::vector<NoteFill> notesAssistAfter(const Board& board, int cellIdx) {
  std::vector<NoteFill> out;
  const int n = static_cast<int>(board.cells().size());
  if (cellIdx < 0 || cellIdx >= n) return out;
  if (board.cells()[static_cast<size_t>(cellIdx)].kind != CellKind::White) {
    return out;
  }
  const std::vector<bool> affected = affectedCells(board, cellIdx);
  // One mask per affected empty cell: the digits that could still go
  // there. Cells next to a broken run get nothing.
  for (int idx = 0; idx < n; ++idx) {
    if (!affected[static_cast<size_t>(idx)]) continue;
    const uint16_t cand = cellCandidates(board, idx);
    if (cand == 0) continue;
    out.push_back(NoteFill{idx, cand});
  }
  return out;
}

}  // namespace kakuro