#pragma once
// Game state: what the player sees and does on top of a puzzle board.
// Digit entry, pencil notes, unlimited undo/redo, restart, timer,
// and save/load of a game in progress. All logic lives here in core.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "core/board.h"

namespace kakuro {

// One change to one cell, as recorded by a move.
struct CellChange {
  int cell = -1;
  int oldDigit = 0;
  int newDigit = 0;
  uint16_t oldNotes = 0;
  uint16_t newNotes = 0;
  // Whether the new digit was filled by a helper (hint, solve, step)
  // rather than typed by the player; the page tints those differently.
  uint8_t oldHelper = 0;
  uint8_t newHelper = 0;
};

// A single undoable action: one or more cell changes applied together.
struct Move {
  std::vector<CellChange> changes;
};

class GameState {
 public:
  explicit GameState(Board puzzle);

  const Board& puzzle() const { return puzzle_; }
  Board& board() { return board_; }
  const Board& board() const { return board_; }

  // --- actions; each returns false when the action is not applicable ---
  // digit: 1..9 to enter, 0 to clear. Entering a digit clears that cell's
  // pencil notes as part of the same move. `helper` marks a digit filled
  // by a helper feature (hint, solve, step by step) instead of the
  // player; the page shows those in a different colour.
  bool setDigit(int r, int c, int digit, bool helper = false);
  bool toggleNote(int r, int c, int digit);
  bool clearNotes(int r, int c);
  // Applies many changes as one move (used by the solve button).
  bool applyChanges(std::vector<CellChange> changes);
  // Marks the game as solved by the engine (solve button); it no longer
  // counts as a win even when the grid is complete.
  void setRevealed(bool revealed);

  void undo();
  void redo();
  bool canUndo() const { return historyPos_ > 0; }
  bool canRedo() const { return historyPos_ < history_.size(); }

  void restart();  // clears digits, notes, timer, revealed and history

  // --- timer, driven by the server ---
  long long elapsedMs() const { return elapsedMs_; }
  void addElapsedMs(long long ms);

  // --- win state ---
  // True when the grid is complete, all runs are valid and the player
  // did not use the solve button.
  bool won() const;
  bool revealed() const { return revealed_; }
  // Timer value at the moment the puzzle was first completed (0 if never).
  long long winTimeMs() const { return winTimeMs_; }

  size_t moveCount() const { return history_.size(); }

  // Per-cell helper flags (1 = the digit was filled by a helper), indexed
  // like Board::cells(); the page tints those digits differently.
  const std::vector<uint8_t>& helperFlags() const { return helper_; }

  // --- session score ---
  // Counters for the win message. A mistake is a digit entry that makes
  // one of its runs invalid (the red flag); a hint is any successful
  // hint request. Restart starts a fresh attempt and clears them.
  long long mistakes() const { return mistakes_; }
  long long hintsUsed() const { return hintsUsed_; }
  void recordMistake() { ++mistakes_; }
  void recordHint() { ++hintsUsed_; }

  // --- save / load ---
  // Self-contained text: embedded puzzle plus digits, notes, timer, flag.
  // Undo history is not part of a save (see DESIGN.md).
  std::string serialize() const;
  static std::optional<GameState> deserialize(const std::string& data, std::string* error);

 private:
  bool applyMove(Move move);
  void revertMove(const Move& move);
  void replayMove(const Move& move);
  void recordWinIfNeeded();
  bool whiteAt(int r, int c) const;

  Board puzzle_;
  Board board_;
  std::vector<Move> history_;
  size_t historyPos_ = 0;  // moves [0, historyPos_) are applied
  long long elapsedMs_ = 0;
  long long winTimeMs_ = 0;
  long long mistakes_ = 0;
  long long hintsUsed_ = 0;
  bool revealed_ = false;
  std::vector<uint8_t> helper_;
};

}  // namespace kakuro