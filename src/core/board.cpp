#include "core/board.h"

#include <algorithm>
#include <sstream>

namespace kakuro {

Board::Board(int rows, int cols) : rows_(rows), cols_(cols) {
  cells_.assign(static_cast<size_t>(rows) * cols, Cell{});
  acrossRunOf_.assign(static_cast<size_t>(rows) * cols, -1);
  downRunOf_.assign(static_cast<size_t>(rows) * cols, -1);
}

bool Board::buildRuns(std::string* error) {
  auto fail = [error](const std::string& msg) {
    if (error) *error = msg;
    return false;
  };

  runs_.clear();
  acrossRuns_.clear();
  downRuns_.clear();
  std::fill(acrossRunOf_.begin(), acrossRunOf_.end(), -1);
  std::fill(downRunOf_.begin(), downRunOf_.end(), -1);
  whiteCount_ = 0;
  for (const Cell& c : cells_) {
    if (c.kind == CellKind::White) ++whiteCount_;
  }

  // Across runs: a clue with clueAcross > 0 starts a run to its right.
  // acrossRunOf/downRunOf store indices into the unified runs_ vector.
  for (int r = 0; r < rows_; ++r) {
    for (int c = 0; c < cols_; ++c) {
      const Cell& cell = cells_[index(r, c)];
      if (cell.kind != CellKind::Clue || cell.clueAcross <= 0) continue;
      Run run;
      run.clueRow = r;
      run.clueCol = c;
      run.sum = cell.clueAcross;
      run.horizontal = true;
      for (int x = c + 1; x < cols_ && cells_[index(r, x)].kind == CellKind::White; ++x) {
        run.cells.push_back(index(r, x));
      }
      int len = static_cast<int>(run.cells.size());
      if (len < 2 || len > 9) {
        std::ostringstream msg;
        msg << "across clue " << run.sum << " at row " << (r + 1) << " column " << (c + 1)
            << " covers a run of " << len << " cells; runs must have 2 to 9 cells";
        return fail(msg.str());
      }
      int runId = static_cast<int>(runs_.size());
      // Every cell of the run points at this same run id.
      for (int idx : run.cells) acrossRunOf_[idx] = runId;
      acrossRuns_.push_back(run);
      runs_.push_back(run);
    }
  }

  // Down runs: a clue with clueDown > 0 starts a run below it.
  for (int c = 0; c < cols_; ++c) {
    for (int r = 0; r < rows_; ++r) {
      const Cell& cell = cells_[index(r, c)];
      if (cell.kind != CellKind::Clue || cell.clueDown <= 0) continue;
      Run run;
      run.clueRow = r;
      run.clueCol = c;
      run.sum = cell.clueDown;
      run.horizontal = false;
      for (int y = r + 1; y < rows_ && cells_[index(y, c)].kind == CellKind::White; ++y) {
        run.cells.push_back(index(y, c));
      }
      int len = static_cast<int>(run.cells.size());
      if (len < 2 || len > 9) {
        std::ostringstream msg;
        msg << "down clue " << run.sum << " at row " << (r + 1) << " column " << (c + 1)
            << " covers a run of " << len << " cells; runs must have 2 to 9 cells";
        return fail(msg.str());
      }
      int runId = static_cast<int>(runs_.size());
      for (int idx : run.cells) downRunOf_[idx] = runId;
      downRuns_.push_back(run);
      runs_.push_back(run);
    }
  }

  // Every white cell needs both an across and a down run (i.e. a clue).
  for (int r = 0; r < rows_; ++r) {
    for (int c = 0; c < cols_; ++c) {
      if (cells_[index(r, c)].kind != CellKind::White) continue;
      if (acrossRunOf_[index(r, c)] < 0) {
        std::ostringstream msg;
        msg << "white cell at row " << (r + 1) << " column " << (c + 1)
            << " has no across clue to its left";
        return fail(msg.str());
      }
      if (downRunOf_[index(r, c)] < 0) {
        std::ostringstream msg;
        msg << "white cell at row " << (r + 1) << " column " << (c + 1)
            << " has no down clue above it";
        return fail(msg.str());
      }
    }
  }

  // Sums must be achievable at all for the run length.
  for (const Run& run : runs_) {
    int len = static_cast<int>(run.cells.size());
    int minSum = len * (len + 1) / 2;
    int maxSum = len * (19 - len) / 2;  // 9 + 8 + ... + (10 - len)
    if (run.sum < minSum || run.sum > maxSum) {
      std::ostringstream msg;
      msg << (run.horizontal ? "across" : "down") << " clue " << run.sum << " at row "
          << (run.clueRow + 1) << " column " << (run.clueCol + 1) << " is impossible for "
          << len << " cells (possible sums are " << minSum << " to " << maxSum << ")";
      return fail(msg.str());
    }
  }

  if (whiteCount_ == 0) return fail("puzzle has no white cells");
  return true;
}

std::string boardToText(const Board& board) {
  std::ostringstream out;
  for (int r = 0; r < board.rows(); ++r) {
    if (r > 0) out << "\n";
    for (int c = 0; c < board.cols(); ++c) {
      if (c > 0) out << " ";
      const Cell& cell = board.cell(r, c);
      switch (cell.kind) {
        case CellKind::Black:
          out << "#";
          break;
        case CellKind::White:
          out << ".";
          break;
        case CellKind::Clue:
          if (cell.clueDown > 0) out << cell.clueDown;
          out << "\\";
          if (cell.clueAcross > 0) out << cell.clueAcross;
          break;
      }
    }
  }
  out << "\n";
  return out.str();
}

}  // namespace kakuro