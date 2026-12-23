#include "core/solver.h"

#include <vector>

#include "core/combinations.h"
#include "core/rules.h"

namespace kakuro {
namespace {

class Solver {
 public:
  Solver(const Board& board, long long nodeLimit)
      : board_(board), nodeLimit_(nodeLimit) {
    size_t n = static_cast<size_t>(board.rows() * board.cols());
    cand_.assign(n, 0);
    runUsed_.assign(board.runs().size(), 0);
  }

  SolveOutcome run() {
    // Entered digits that already break a rule mean "no solution".
    for (RunStatus s : allRunStatuses(board_)) {
      if (runStatusIsBad(s)) return finish(SolveResult::None);
    }
    applyEnteredDigits();
    if (!initCandidates()) return finish(SolveResult::None);
    search();
    if (solutionsFound_ >= 2) return finish(SolveResult::Multiple);
    if (hitLimit_) return finish(SolveResult::Limit);
    return finish(solutionsFound_ == 1 ? SolveResult::Unique : SolveResult::None);
  }

 private:
  // Folds already entered digits into the per-run used masks so that
  // candidate computation and propagation respect them.
  void applyEnteredDigits() {
    for (int idx = 0; idx < static_cast<int>(board_.cells().size()); ++idx) {
      const Cell& cell = board_.cells()[static_cast<size_t>(idx)];
      if (cell.kind != CellKind::White || cell.digit == 0) continue;
      uint16_t bit = static_cast<uint16_t>(1) << (cell.digit - 1);
      int r = board_.rowOf(idx);
      int c = board_.colOf(idx);
      runUsed_[static_cast<size_t>(board_.acrossRunOf(r, c))] |= bit;
      runUsed_[static_cast<size_t>(board_.downRunOf(r, c))] |= bit;
    }
  }

  // Candidate masks for every unassigned white cell, respecting entered
  // digits. Assigned cells keep cand 0; the search skips them.
  bool initCandidates() {
    for (int r = 0; r < board_.rows(); ++r) {
      for (int c = 0; c < board_.cols(); ++c) {
        int idx = board_.index(r, c);
        if (board_.cell(r, c).kind != CellKind::White) continue;
        if (board_.cell(r, c).digit != 0) continue;
        uint16_t cand = cellCandidates(idx);
        if (cand == 0) return false;
        cand_[idx] = cand;
      }
    }
    return true;
  }

  // Digits still possible for an unassigned white cell: present in some
  // combination of both of its runs, and not already used in either run.
  uint16_t cellCandidates(int idx) const {
    int ar = board_.acrossRunOf(board_.rowOf(idx), board_.colOf(idx));
    int dr = board_.downRunOf(board_.rowOf(idx), board_.colOf(idx));
    const Run& a = board_.runs()[static_cast<size_t>(ar)];
    const Run& d = board_.runs()[static_cast<size_t>(dr)];
    uint16_t usedA = runUsed_[static_cast<size_t>(ar)];
    uint16_t usedD = runUsed_[static_cast<size_t>(dr)];
    uint16_t ca = allowedDigitsForRun(a.sum, static_cast<int>(a.cells.size()), usedA);
    uint16_t cd = allowedDigitsForRun(d.sum, static_cast<int>(d.cells.size()), usedD);
    return static_cast<uint16_t>(ca & ~usedA & cd & ~usedD);
  }

  bool search() {
    if (solutionsFound_ >= 2 || hitLimit_) return true;
    if (++nodes_ > nodeLimit_) {
      hitLimit_ = true;
      return true;
    }
    // MRV: unassigned cell with the fewest candidates.
    int best = -1;
    int bestCount = 100;
    for (int idx = 0; idx < static_cast<int>(board_.cells().size()); ++idx) {
      if (board_.cells()[static_cast<size_t>(idx)].kind != CellKind::White) continue;
      if (board_.cells()[static_cast<size_t>(idx)].digit != 0) continue;
      int count = maskPopcount(cand_[static_cast<size_t>(idx)]);
      if (count == 0) return false;  // dead end (propagation usually catches this)
      if (count < bestCount) {
        bestCount = count;
        best = idx;
      }
    }
    if (best < 0) {
      // Every white cell has a digit: one solution found.
      ++solutionsFound_;
      if (solutionsFound_ == 1) firstSolution_ = board_;
      if (solutionsFound_ == 2) secondSolution_ = board_;
      return solutionsFound_ >= 2;
    }

    uint16_t mask = cand_[static_cast<size_t>(best)];
    while (mask != 0) {
      uint16_t bit = static_cast<uint16_t>(mask & (static_cast<uint16_t>(-mask)));
      int digit = maskPopcount(static_cast<uint16_t>(bit - 1)) + 1;
      std::vector<uint16_t> saved = cand_;
      bool ok = assign(best, digit);
      bool stop = false;
      if (ok) stop = search();
      // Restore state no matter what happened below.
      cand_ = std::move(saved);
      undoAssign(best, digit);
      if (stop) return true;
      mask = static_cast<uint16_t>(mask ^ bit);
    }
    return false;
  }

  // Places `digit` on cell `idx` and propagates to both runs.
  // On failure the board state stays modified; the caller must undoAssign.
  bool assign(int idx, int digit) {
    uint16_t bit = static_cast<uint16_t>(1) << (digit - 1);
    int r = board_.rowOf(idx);
    int c = board_.colOf(idx);
    board_.cell(r, c).digit = digit;
    int runIdx[2] = {board_.acrossRunOf(r, c), board_.downRunOf(r, c)};
    for (int ri : runIdx) {
      runUsed_[static_cast<size_t>(ri)] =
          static_cast<uint16_t>(runUsed_[static_cast<size_t>(ri)] | bit);
    }
    for (int ri : runIdx) {
      const Run& run = board_.runs()[static_cast<size_t>(ri)];
      uint16_t used = runUsed_[static_cast<size_t>(ri)];
      uint16_t allowed =
          static_cast<uint16_t>(allowedDigitsForRun(run.sum,
                                                    static_cast<int>(run.cells.size()),
                                                    used) &
                                ~used);
      for (int x : run.cells) {
        if (x == idx) continue;
        if (board_.cells()[static_cast<size_t>(x)].digit != 0) continue;
        cand_[static_cast<size_t>(x)] =
            static_cast<uint16_t>(cand_[static_cast<size_t>(x)] & allowed);
        if (cand_[static_cast<size_t>(x)] == 0) return false;
      }
    }
    return true;
  }

  void undoAssign(int idx, int digit) {
    uint16_t bit = static_cast<uint16_t>(1) << (digit - 1);
    int r = board_.rowOf(idx);
    int c = board_.colOf(idx);
    board_.cell(r, c).digit = 0;
    int runIdx[2] = {board_.acrossRunOf(r, c), board_.downRunOf(r, c)};
    for (int ri : runIdx) {
      runUsed_[static_cast<size_t>(ri)] =
          static_cast<uint16_t>(runUsed_[static_cast<size_t>(ri)] & ~bit);
    }
  }

  SolveOutcome finish(SolveResult result) {
    SolveOutcome out;
    out.result = result;
    out.nodes = nodes_;
    if (firstSolution_.has_value()) out.solution = firstSolution_;
    if (secondSolution_.has_value()) out.second = secondSolution_;
    return out;
  }

  Board board_;
  long long nodeLimit_;
  std::vector<uint16_t> cand_;
  std::vector<uint16_t> runUsed_;
  long long nodes_ = 0;
  bool hitLimit_ = false;
  int solutionsFound_ = 0;
  std::optional<Board> firstSolution_;
  std::optional<Board> secondSolution_;
};

}  // namespace

SolveOutcome solveBoard(const Board& board, long long nodeLimit) {
  Solver solver(board, nodeLimit);
  return solver.run();
}

}  // namespace kakuro