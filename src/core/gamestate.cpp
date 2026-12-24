#include "core/gamestate.h"

#include <algorithm>
#include <cstdlib>
#include <sstream>

#include "core/parser.h"
#include "core/rules.h"

namespace kakuro {

GameState::GameState(Board puzzle) : puzzle_(std::move(puzzle)) {
  board_ = puzzle_;
  // Puzzle files never contain digits or notes; be safe anyway.
  for (Cell& cell : board_.cells()) {
    cell.digit = 0;
    cell.notes = 0;
  }
  helper_.assign(board_.cells().size(), 0);
  try_.assign(board_.cells().size(), 0);
  trySnap_.assign(board_.cells().size(), TrySnap{});
}

bool GameState::whiteAt(int r, int c) const {
  return board_.inBounds(r, c) && board_.cell(r, c).kind == CellKind::White;
}

bool GameState::setDigit(int r, int c, int digit, bool helper) {
  if (!whiteAt(r, c)) return false;
  if (digit < 0 || digit > 9) return false;
  Cell& cell = board_.cell(r, c);
  int idx = board_.index(r, c);
  uint8_t newHelper = helper ? 1 : 0;
  if (cell.digit == digit && cell.notes == 0 &&
      helper_[static_cast<size_t>(idx)] == newHelper) {
    return false;  // nothing changes
  }
  Move move;
  CellChange change;
  change.cell = idx;
  change.oldDigit = cell.digit;
  change.newDigit = digit;
  change.oldNotes = cell.notes;
  change.newNotes = 0;  // entering a digit clears pencil notes
  change.oldHelper = helper_[static_cast<size_t>(idx)];
  change.newHelper = newHelper;
  move.changes.push_back(change);
  // Assist modes act on a digit the player typed — never on a helper
  // fill, never on a clear, never in try mode. The extra changes join
  // the same move, so one Undo reverts the lot. They are computed from
  // the board as it will be after the typed digit; the hidden solution
  // is never looked at.
  if (digit > 0 && !helper && !tryMode_ && assistMode_ != AssistMode::Classic) {
    replayMove(move);  // see the board as it will be (move so far: this digit)
    if (assistMode_ == AssistMode::Lazy) {
      for (const ForcedFill& f : forcedFillsAfter(board_, idx)) {
        const int fr = board_.rowOf(f.cell);
        const int fc = board_.colOf(f.cell);
        const Cell& fcell = board_.cell(fr, fc);
        CellChange fcChange;
        fcChange.cell = f.cell;
        fcChange.oldDigit = fcell.digit;
        fcChange.newDigit = f.digit;
        fcChange.oldNotes = fcell.notes;
        fcChange.newNotes = 0;
        fcChange.oldHelper = helper_[static_cast<size_t>(f.cell)];
        fcChange.newHelper = 1;  // the page tints helper fills
        move.changes.push_back(fcChange);
      }
      // A Lazy batch that completes the grid: the win message says so.
      if (move.changes.size() > 1) lazyPending_ = true;
    } else {  // AssistMode::Notes
      for (const NoteFill& nf : notesAssistAfter(board_, idx)) {
        const int nr = board_.rowOf(nf.cell);
        const int nc = board_.colOf(nf.cell);
        const Cell& ncell = board_.cell(nr, nc);
        CellChange ncChange;
        ncChange.cell = nf.cell;
        ncChange.oldDigit = ncell.digit;  // 0: notes only on empty cells
        ncChange.newDigit = 0;
        ncChange.oldNotes = ncell.notes;
        ncChange.newNotes = nf.mask;
        ncChange.oldHelper = helper_[static_cast<size_t>(nf.cell)];
        ncChange.newHelper = 0;
        move.changes.push_back(ncChange);
      }
    }
    // No revert needed: applyMove replays the whole move, and the typed
    // digit is simply set to its new value a second time.
  }
  return applyMove(std::move(move));
}

bool GameState::toggleNote(int r, int c, int digit) {
  if (!whiteAt(r, c)) return false;
  if (digit < 1 || digit > 9) return false;
  Cell& cell = board_.cell(r, c);
  if (cell.digit != 0) return false;  // notes only on empty cells
  Move move;
  CellChange change;
  change.cell = board_.index(r, c);
  change.oldNotes = cell.notes;
  uint16_t bit = static_cast<uint16_t>(1) << (digit - 1);
  change.newNotes = static_cast<uint16_t>(cell.notes ^ bit);
  if (change.oldNotes == change.newNotes) return false;
  move.changes.push_back(change);
  return applyMove(std::move(move));
}

bool GameState::clearNotes(int r, int c) {
  if (!whiteAt(r, c)) return false;
  Cell& cell = board_.cell(r, c);
  if (cell.notes == 0) return false;
  Move move;
  CellChange change;
  change.cell = board_.index(r, c);
  change.oldNotes = cell.notes;
  move.changes.push_back(change);
  return applyMove(std::move(move));
}

bool GameState::applyChanges(std::vector<CellChange> changes) {
  if (changes.empty()) return false;
  Move move;
  move.changes = std::move(changes);
  return applyMove(std::move(move));
}

void GameState::setRevealed(bool revealed) {
  revealed_ = revealed;
  if (revealed) winTimeMs_ = 0;
}

bool GameState::applyMove(Move move) {
  if (move.changes.empty()) return false;
  // A new action after undo drops the redo tail.
  history_.resize(historyPos_);
  replayMove(move);
  history_.push_back(std::move(move));
  historyPos_ = history_.size();
  recordWinIfNeeded();
  return true;
}

void GameState::replayMove(const Move& move) {
  for (const CellChange& ch : move.changes) {
    int r = board_.rowOf(ch.cell);
    int c = board_.colOf(ch.cell);
    Cell& cell = board_.cell(r, c);
    cell.digit = ch.newDigit;
    cell.notes = ch.newNotes;
    helper_[static_cast<size_t>(ch.cell)] = ch.newHelper;
  }
}

void GameState::revertMove(const Move& move) {
  for (const CellChange& ch : move.changes) {
    int r = board_.rowOf(ch.cell);
    int c = board_.colOf(ch.cell);
    Cell& cell = board_.cell(r, c);
    cell.digit = ch.oldDigit;
    cell.notes = ch.oldNotes;
    helper_[static_cast<size_t>(ch.cell)] = ch.oldHelper;
  }
}

void GameState::undo() {
  if (!canUndo()) return;
  --historyPos_;
  revertMove(history_[historyPos_]);
}

void GameState::redo() {
  if (!canRedo()) return;
  replayMove(history_[historyPos_]);
  ++historyPos_;
  recordWinIfNeeded();
}

void GameState::restart() {
  board_ = puzzle_;
  for (Cell& cell : board_.cells()) {
    cell.digit = 0;
    cell.notes = 0;
  }
  history_.clear();
  historyPos_ = 0;
  elapsedMs_ = 0;
  winTimeMs_ = 0;
  mistakes_ = 0;
  hintsUsed_ = 0;
  revealed_ = false;
  winUsedLazy_ = false;
  std::fill(helper_.begin(), helper_.end(), 0);
  // A fresh attempt drops every guess; the try-mode switch itself is a
  // setting, so it survives the restart.
  std::fill(try_.begin(), try_.end(), 0);
  std::fill(trySnap_.begin(), trySnap_.end(), TrySnap{});
}

void GameState::addElapsedMs(long long ms) {
  if (ms <= 0) return;
  elapsedMs_ += ms;
}

bool GameState::won() const {
  if (revealed_) return false;
  return puzzleComplete(board_);
}

void GameState::recordWinIfNeeded() {
  if (winTimeMs_ == 0 && won()) winTimeMs_ = elapsedMs_;
  // The winning move included a Lazy batch? The win message says so.
  if (lazyPending_ && won()) winUsedLazy_ = true;
  lazyPending_ = false;
}

// --- Try mode -----------------------------------------------------------

bool GameState::setTryDigit(int r, int c, int digit) {
  if (!whiteAt(r, c)) return false;
  if (digit < 1 || digit > 9) return false;
  const int idx = board_.index(r, c);
  Cell& cell = board_.cell(r, c);
  if (try_[static_cast<size_t>(idx)] == 0) {
    // First guess on this cell: remember what Discard has to restore.
    trySnap_[static_cast<size_t>(idx)] = TrySnap{cell.digit, cell.notes};
    try_[static_cast<size_t>(idx)] = 1;
    cell.digit = digit;
    cell.notes = 0;
    return true;
  }
  if (cell.digit == digit && cell.notes == 0) return false;  // no change
  cell.digit = digit;
  cell.notes = 0;
  return true;
}

bool GameState::clearGuessAt(int r, int c) {
  if (!whiteAt(r, c)) return false;
  const int idx = board_.index(r, c);
  if (try_[static_cast<size_t>(idx)] == 0) return false;
  Cell& cell = board_.cell(r, c);
  cell.digit = trySnap_[static_cast<size_t>(idx)].digit;
  cell.notes = trySnap_[static_cast<size_t>(idx)].notes;
  try_[static_cast<size_t>(idx)] = 0;
  trySnap_[static_cast<size_t>(idx)] = TrySnap{};
  return true;
}

bool GameState::keepGuesses() {
  bool any = false;
  for (size_t i = 0; i < try_.size(); ++i) {
    if (try_[i] != 0) {
      try_[i] = 0;
      // A kept guess is the player's own digit now, not a helper fill.
      helper_[i] = 0;
      trySnap_[i] = TrySnap{};
      any = true;
    }
  }
  return any;
}

bool GameState::discardGuesses() {
  bool any = false;
  for (size_t i = 0; i < try_.size(); ++i) {
    if (try_[i] != 0) {
      Cell& cell = board_.cell(board_.rowOf(static_cast<int>(i)),
                               board_.colOf(static_cast<int>(i)));
      cell.digit = trySnap_[i].digit;
      cell.notes = trySnap_[i].notes;
      try_[i] = 0;
      trySnap_[i] = TrySnap{};
      any = true;
    }
  }
  return any;
}

bool GameState::hasGuesses() const {
  for (uint8_t f : try_) {
    if (f != 0) return true;
  }
  return false;
}

std::vector<int> GameState::lastFilledCells() const {
  std::vector<int> out;
  if (historyPos_ == 0) return out;
  for (const CellChange& ch : history_[historyPos_ - 1].changes) {
    if (ch.newDigit > 0 && ch.oldDigit != ch.newDigit) out.push_back(ch.cell);
  }
  return out;
}

std::string GameState::serialize() const {
  std::ostringstream out;
  out << "KAKURO1\n";
  out << "PUZZLE\n" << boardToText(puzzle_) << "ENDPUZZLE\n";
  out << "ELAPSED " << elapsedMs_ << "\n";
  out << "REVEALED " << (revealed_ ? 1 : 0) << "\n";
  out << "SCORE " << mistakes_ << " " << hintsUsed_ << "\n";
  out << "TRY " << (tryMode_ ? 1 : 0) << "\n";
  out << "ASSIST " << assistModeName(assistMode_) << "\n";
  for (int idx = 0; idx < static_cast<int>(board_.cells().size()); ++idx) {
    const Cell& cell = board_.cells()[static_cast<size_t>(idx)];
    if (cell.digit > 0) out << "D " << idx << " " << cell.digit << "\n";
    if (cell.notes != 0) out << "N " << idx << " " << cell.notes << "\n";
    if (helper_[static_cast<size_t>(idx)] != 0) out << "H " << idx << "\n";
    if (try_[static_cast<size_t>(idx)] != 0) {
      // Guess line: current digit and notes, plus the snapshot Discard
      // restores after a refresh.
      out << "T " << idx << " " << cell.digit << " " << cell.notes << " "
          << trySnap_[static_cast<size_t>(idx)].digit << " "
          << trySnap_[static_cast<size_t>(idx)].notes << "\n";
    }
  }
  return out.str();
}

std::optional<GameState> GameState::deserialize(const std::string& data, std::string* error) {
  if (error) error->clear();
  auto fail = [error](const std::string& msg) {
    if (error) *error = msg;
    return std::nullopt;
  };
  std::istringstream in(data);
  std::string line;
  if (!std::getline(in, line) || line != "KAKURO1") {
    return fail("not a Kakuro save file (missing KAKURO1 header)");
  }
  // Puzzle text up to ENDPUZZLE.
  std::string puzzleText;
  bool inPuzzle = false;
  bool sawPuzzle = false;
  long long elapsed = 0;
  int revealed = 0;
  long long mistakes = 0;
  long long hints = 0;
  std::vector<std::pair<int, int>> digits;   // (cell, digit)
  std::vector<std::pair<int, int>> notes;    // (cell, mask)
  std::vector<int> helperCells;              // cells filled by a helper
  int tryMode = 0;
  struct TryGuess {
    int cell;
    int digit;
    uint16_t notes;
    int oldDigit;
    uint16_t oldNotes;
  };
  std::vector<TryGuess> guesses;
  AssistMode assistMode = AssistMode::Classic;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line == "ENDPUZZLE") {
      if (!inPuzzle) return fail("ENDPUZZLE without PUZZLE");
      inPuzzle = false;
      sawPuzzle = true;
      continue;
    }
    if (inPuzzle) {
      puzzleText += line;
      puzzleText += "\n";
      continue;
    }
    if (line == "PUZZLE") {
      inPuzzle = true;
      continue;
    }
    if (line.rfind("ELAPSED ", 0) == 0) {
      elapsed = std::atoll(line.c_str() + 8);
      continue;
    }
    if (line.rfind("REVEALED ", 0) == 0) {
      revealed = std::atoi(line.c_str() + 9);
      continue;
    }
    if (line.rfind("SCORE ", 0) == 0) {
      // Older saves may lack the line; the counters then start at zero.
      std::sscanf(line.c_str(), "SCORE %lld %lld", &mistakes, &hints);
      continue;
    }
    if (line.rfind("D ", 0) == 0) {
      int cell = 0, digit = 0;
      if (std::sscanf(line.c_str(), "D %d %d", &cell, &digit) != 2) {
        return fail("malformed D line: " + line);
      }
      digits.emplace_back(cell, digit);
      continue;
    }
    if (line.rfind("N ", 0) == 0) {
      int cell = 0, mask = 0;
      if (std::sscanf(line.c_str(), "N %d %d", &cell, &mask) != 2) {
        return fail("malformed N line: " + line);
      }
      notes.emplace_back(cell, mask);
      continue;
    }
    if (line.rfind("H ", 0) == 0) {
      // Older saves lack the line; those cells simply are not helper
      // filled.
      int cell = 0;
      if (std::sscanf(line.c_str(), "H %d", &cell) != 1) {
        return fail("malformed H line: " + line);
      }
      helperCells.push_back(cell);
      continue;
    }
    if (line.rfind("TRY ", 0) == 0) {
      // Older saves lack the line; try mode then starts off.
      tryMode = std::atoi(line.c_str() + 4);
      continue;
    }
    if (line.rfind("ASSIST ", 0) == 0) {
      // Older saves lack the line; the assist mode then starts Classic.
      const std::string name = line.substr(7);
      if (!parseAssistMode(name, &assistMode)) {
        return fail("unknown assist mode in save: " + name);
      }
      continue;
    }
    if (line.rfind("T ", 0) == 0) {
      int cell = 0, digit = 0, notes = 0, oldDigit = 0, oldNotes = 0;
      if (std::sscanf(line.c_str(), "T %d %d %d %d %d",
                      &cell, &digit, &notes, &oldDigit, &oldNotes) != 5) {
        return fail("malformed T line: " + line);
      }
      guesses.emplace_back(TryGuess{cell, digit,
                                    static_cast<uint16_t>(notes),
                                    oldDigit,
                                    static_cast<uint16_t>(oldNotes)});
      continue;
    }
    return fail("unknown save line: " + line);
  }
  if (!sawPuzzle) return fail("save file has no PUZZLE section");

  std::string parseErr;
  auto puzzle = parsePuzzleText(puzzleText, &parseErr);
  if (!puzzle) return fail("embedded puzzle is invalid: " + parseErr);

  auto state = std::make_optional(GameState(std::move(*puzzle)));
  GameState& gs = *state;
  gs.mistakes_ = mistakes;
  gs.hintsUsed_ = hints;
  for (const auto& [cell, digit] : digits) {
    if (cell < 0 || cell >= static_cast<int>(gs.board().cells().size())) {
      return fail("save refers to cell " + std::to_string(cell) + " which does not exist");
    }
    gs.board().cells()[static_cast<size_t>(cell)].digit = digit;
  }
  for (const auto& [cell, mask] : notes) {
    if (cell < 0 || cell >= static_cast<int>(gs.board().cells().size())) {
      return fail("save refers to cell " + std::to_string(cell) + " which does not exist");
    }
    gs.board().cells()[static_cast<size_t>(cell)].notes = static_cast<uint16_t>(mask);
  }
  for (int cell : helperCells) {
    if (cell < 0 || cell >= static_cast<int>(gs.helperFlags().size())) {
      return fail("save refers to cell " + std::to_string(cell) + " which does not exist");
    }
    gs.helper_[static_cast<size_t>(cell)] = 1;
  }
  gs.tryMode_ = tryMode != 0;
  gs.assistMode_ = assistMode;
  for (const TryGuess& g : guesses) {
    if (g.cell < 0 || g.cell >= static_cast<int>(gs.tryFlags().size())) {
      return fail("save refers to cell " + std::to_string(g.cell) + " which does not exist");
    }
    Cell& cell = gs.board().cell(gs.board().rowOf(g.cell), gs.board().colOf(g.cell));
    cell.digit = g.digit;
    cell.notes = g.notes;
    gs.try_[static_cast<size_t>(g.cell)] = 1;
    gs.trySnap_[static_cast<size_t>(g.cell)] = GameState::TrySnap{g.oldDigit, g.oldNotes};
  }
  gs.elapsedMs_ = elapsed;
  gs.revealed_ = revealed != 0;
  if (gs.won()) gs.winTimeMs_ = elapsed;
  return state;
}

}  // namespace kakuro