#pragma once
// Game state: what the player sees and does on top of a puzzle board.
// Digit entry, pencil notes, unlimited undo/redo, restart, timer,
// and save/load of a game in progress. All logic lives here in core.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "core/assist.h"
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

  // --- assist setting (item 6) -------------------------------------------
  // What happens right after the player types a digit: Classic does
  // nothing, Notes fills the possible digits as pencil notes, Lazy also
  // fills the digits that are now forced. The extra changes join the
  // digit's own move, so one Undo reverts the lot. The server remembers
  // the setting between games; the save file carries it too.
  AssistMode assistMode() const { return assistMode_; }
  void setAssistMode(AssistMode mode) { assistMode_ = mode; }

  // --- Try mode (item 6): guesses the player can Keep or Discard -----
  // While try mode is on, typed digits are guesses: they look different
  // and a guess remembers the cell's previous digit and notes, so
  // Discard restores the board exactly. Guesses are not undo moves;
  // Keep and Discard apply to every guess at once.
  bool tryMode() const { return tryMode_; }
  void setTryMode(bool on) { tryMode_ = on; }
  bool setTryDigit(int r, int c, int digit);
  // Drops the single guess on that cell (restores what was there).
  bool clearGuessAt(int r, int c);
  bool keepGuesses();
  bool discardGuesses();
  bool hasGuesses() const;
  const std::vector<uint8_t>& tryFlags() const { return try_; }

  // Flat indices of the cells that received a new digit in the most
  // recent move, in move order (the page staggers Lazy fills with it).
  // Empty when there is no move yet.
  std::vector<int> lastFilledCells() const;

  // True when the winning move included a Lazy batch fill; the win
  // message says so. beginLazyBatch marks the batch that follows.
  bool winUsedLazy() const { return winUsedLazy_; }
  void beginLazyBatch() { lazyPending_ = true; }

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
  // Try mode: the mode flag, per-cell guess flags and the snapshot each
  // guess took of the cell's previous digit and notes.
  bool tryMode_ = false;
  std::vector<uint8_t> try_;
  struct TrySnap {
    int digit = 0;
    uint16_t notes = 0;
  };
  std::vector<TrySnap> trySnap_;
  AssistMode assistMode_ = AssistMode::Classic;
  bool winUsedLazy_ = false;
  bool lazyPending_ = false;
};

}  // namespace kakuro