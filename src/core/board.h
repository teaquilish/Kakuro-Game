#pragma once
// Core board model: cells, runs, and the grid itself.
// Part of src/core: no server dependencies allowed here.

#include <cstdint>
#include <ostream>
#include <string>
#include <vector>

namespace kakuro {

// Maximum grid dimension accepted by the parser and generator.
inline constexpr int kMaxDim = 32;

enum class CellKind : uint8_t {
  Black,  // no clue, no digit
  Clue,   // holds one or two run sums
  White,  // playable cell
};

inline std::ostream& operator<<(std::ostream& os, CellKind kind) {
  switch (kind) {
    case CellKind::Black: return os << "Black";
    case CellKind::Clue: return os << "Clue";
    case CellKind::White: return os << "White";
  }
  return os << "CellKind(?)";
}

struct Cell {
  CellKind kind = CellKind::Black;
  int clueDown = 0;    // down sum; 0 means "no down clue"
  int clueAcross = 0;  // across sum; 0 means "no across clue"
  int digit = 0;       // white cell: 0 = empty, 1..9 = entered digit
  uint16_t notes = 0;  // white cell: bit (d-1) set means pencil note d
};

// One unbroken line of white cells (2..9 cells) with its clue.
struct Run {
  int clueRow = 0;
  int clueCol = 0;
  int sum = 0;
  bool horizontal = true;
  std::vector<int> cells;  // flat indices into Board cells
};

class Board {
 public:
  Board() = default;
  Board(int rows, int cols);

  int rows() const { return rows_; }
  int cols() const { return cols_; }
  bool empty() const { return rows_ == 0 || cols_ == 0; }

  bool inBounds(int r, int c) const { return r >= 0 && r < rows_ && c >= 0 && c < cols_; }
  int index(int r, int c) const { return r * cols_ + c; }
  int rowOf(int idx) const { return idx / cols_; }
  int colOf(int idx) const { return idx % cols_; }

  const Cell& cell(int r, int c) const { return cells_[index(r, c)]; }
  Cell& cell(int r, int c) { return cells_[index(r, c)]; }
  const std::vector<Cell>& cells() const { return cells_; }
  std::vector<Cell>& cells() { return cells_; }

  const std::vector<Run>& runs() const { return runs_; }
  const std::vector<Run>& acrossRuns() const { return acrossRuns_; }
  const std::vector<Run>& downRuns() const { return downRuns_; }

  // For a white cell: index into acrossRuns()/downRuns(), or -1 if not white.
  int acrossRunOf(int r, int c) const { return acrossRunOf_[index(r, c)]; }
  int downRunOf(int r, int c) const { return downRunOf_[index(r, c)]; }

  int whiteCellCount() const { return whiteCount_; }

  // Builds all runs from clue cells and validates the board.
  // Returns false and fills *error on the first problem found.
  bool buildRuns(std::string* error);

 private:
  int rows_ = 0;
  int cols_ = 0;
  std::vector<Cell> cells_;
  std::vector<Run> runs_;
  std::vector<Run> acrossRuns_;
  std::vector<Run> downRuns_;
  std::vector<int> acrossRunOf_;
  std::vector<int> downRunOf_;
  int whiteCount_ = 0;
};

// Serializes a board to puzzle file text (clues and white cells only;
// digits and notes are not part of a puzzle file).
std::string boardToText(const Board& board);

}  // namespace kakuro