// Tests for game state: entry, notes, undo/redo, restart, timer, save/load.
#include <sstream>
#include <string>

#include "core/gamestate.h"
#include "core/parser.h"
#include "test_framework.h"

using kakuro::Board;
using kakuro::GameState;

namespace {

GameState specGame() {
  std::string err;
  auto board = kakuro::parsePuzzleText("# 4\\ 3\\\n\\3 . .\n\\4 . .\n", &err);
  if (!board) std::cerr << "parse failed: " << err << "\n";
  return GameState(*board);
}

void testSetDigit() {
  GameState gs = specGame();
  CHECK(gs.setDigit(1, 1, 5));
  CHECK_EQ(gs.board().cell(1, 1).digit, 5);
  CHECK_EQ(gs.moveCount(), 1u);
  // Reject: black cell, clue cell, out of bounds, digit out of range.
  CHECK(!gs.setDigit(0, 0, 5));
  CHECK(!gs.setDigit(0, 1, 5));
  CHECK(!gs.setDigit(9, 9, 5));
  CHECK(!gs.setDigit(1, 1, 10));
  CHECK(!gs.setDigit(1, 1, 0 - 1));
  // Replace an existing digit.
  CHECK(gs.setDigit(1, 1, 7));
  CHECK_EQ(gs.board().cell(1, 1).digit, 7);
  // Clearing with 0.
  CHECK(gs.setDigit(1, 1, 0));
  CHECK_EQ(gs.board().cell(1, 1).digit, 0);
  // Setting the same digit again with no notes is a no-op.
  CHECK(gs.setDigit(1, 1, 3));
  CHECK(!gs.setDigit(1, 1, 3));
  // Moves so far: 5, 7, clear, 3.
  CHECK_EQ(gs.moveCount(), 4u);
}

void testNotes() {
  GameState gs = specGame();
  CHECK(gs.toggleNote(1, 1, 4));
  CHECK(gs.toggleNote(1, 1, 7));
  uint16_t expected = static_cast<uint16_t>((1u << 3) | (1u << 6));
  CHECK_EQ(gs.board().cell(1, 1).notes, expected);
  // Toggling 4 off again.
  CHECK(gs.toggleNote(1, 1, 4));
  CHECK_EQ(gs.board().cell(1, 1).notes, static_cast<uint16_t>(1u << 6));
  // Invalid digits.
  CHECK(!gs.toggleNote(1, 1, 0));
  CHECK(!gs.toggleNote(1, 1, 10));
  // Notes only on empty cells.
  gs.setDigit(1, 2, 2);
  CHECK(!gs.toggleNote(1, 2, 5));
  // Clear notes.
  CHECK(gs.clearNotes(1, 1));
  CHECK_EQ(gs.board().cell(1, 1).notes, 0);
  CHECK(!gs.clearNotes(1, 1));  // nothing to clear
}

void testDigitClearsNotesInOneMove() {
  GameState gs = specGame();
  gs.toggleNote(1, 1, 4);
  gs.setDigit(1, 1, 6);
  CHECK_EQ(gs.board().cell(1, 1).digit, 6);
  CHECK_EQ(gs.board().cell(1, 1).notes, 0);
  // One undo restores both the empty digit and the note.
  gs.undo();
  CHECK_EQ(gs.board().cell(1, 1).digit, 0);
  CHECK_EQ(gs.board().cell(1, 1).notes, static_cast<uint16_t>(1u << 3));
}

void testUndoRedo() {
  GameState gs = specGame();
  CHECK(!gs.canUndo());
  CHECK(!gs.canRedo());
  for (int i = 1; i <= 50; ++i) {
    // Alternate between the two white cells of row 1; digits always differ
    // from the previous value on the same cell, so every move applies.
    CHECK(gs.setDigit(1, 1 + (i % 2), (i % 9) + 1));
  }
  CHECK_EQ(gs.moveCount(), 50u);
  // Unlimited undo down to the start.
  for (int i = 0; i < 50; ++i) gs.undo();
  CHECK(!gs.canUndo());
  CHECK(gs.canRedo());
  CHECK_EQ(gs.board().cell(1, 1).digit, 0);
  CHECK_EQ(gs.board().cell(1, 2).digit, 0);
  for (int i = 0; i < 50; ++i) gs.redo();
  CHECK(!gs.canRedo());
  CHECK_EQ(gs.moveCount(), 50u);
}

void testRedoTruncatedByNewMove() {
  GameState gs = specGame();
  gs.setDigit(1, 1, 1);
  gs.setDigit(1, 2, 2);
  gs.undo();
  gs.undo();
  CHECK(gs.canRedo());
  gs.setDigit(2, 1, 3);
  CHECK(!gs.canRedo());
  // A new move after undoing everything drops the old moves.
  CHECK_EQ(gs.moveCount(), 1u);
  gs.undo();
  CHECK_EQ(gs.board().cell(1, 2).digit, 0);
}

void testRestart() {
  GameState gs = specGame();
  gs.setDigit(1, 1, 1);
  gs.toggleNote(1, 2, 5);
  gs.addElapsedMs(12345);
  gs.setRevealed(true);
  gs.restart();
  CHECK_EQ(gs.board().cell(1, 1).digit, 0);
  CHECK_EQ(gs.board().cell(1, 2).notes, 0);
  CHECK_EQ(gs.elapsedMs(), 0);
  CHECK(!gs.revealed());
  CHECK_EQ(gs.moveCount(), 0u);
  CHECK(!gs.canUndo());
  // The puzzle clues survive a restart.
  CHECK_EQ(gs.board().cell(0, 1).clueDown, 4);
}

void testTimer() {
  GameState gs = specGame();
  gs.addElapsedMs(1000);
  gs.addElapsedMs(500);
  CHECK_EQ(gs.elapsedMs(), 1500);
  gs.addElapsedMs(-5);  // ignored
  CHECK_EQ(gs.elapsedMs(), 1500);
}

void testWinAndWinTime() {
  GameState gs = specGame();
  gs.addElapsedMs(60000);
  // The unique solution: row 1 = 1 2, row 2 = 3 1.
  gs.setDigit(1, 1, 1);
  gs.setDigit(1, 2, 2);
  gs.setDigit(2, 1, 3);
  CHECK(!gs.won());
  gs.setDigit(2, 2, 1);
  CHECK(gs.won());
  CHECK_EQ(gs.winTimeMs(), 60000);
  // Undoing the winning move un-wins.
  gs.undo();
  CHECK(!gs.won());
  // Redoing wins again; win time stays the first completion.
  gs.redo();
  CHECK(gs.won());
}

void testRevealedDoesNotCountAsWin() {
  GameState gs = specGame();
  gs.setDigit(1, 1, 1);
  gs.setDigit(1, 2, 2);
  gs.setDigit(2, 1, 3);
  gs.setDigit(2, 2, 1);
  CHECK(gs.won());
  gs.setRevealed(true);
  CHECK(!gs.won());
  CHECK_EQ(gs.winTimeMs(), 0);
}

void testBatchMoveIsOneUndo() {
  GameState gs = specGame();
  std::vector<kakuro::CellChange> changes;
  for (int r = 1; r <= 2; ++r) {
    for (int c = 1; c <= 2; ++c) {
      kakuro::CellChange ch;
      ch.cell = gs.board().index(r, c);
      ch.newDigit = r + c;  // arbitrary distinct-ish digits for the test
      changes.push_back(ch);
    }
  }
  CHECK(gs.applyChanges(changes));
  CHECK_EQ(gs.moveCount(), 1u);
  CHECK(!gs.applyChanges({}));  // empty batch rejected
  CHECK_EQ(gs.moveCount(), 1u);
  gs.undo();
  CHECK_EQ(gs.board().cell(1, 1).digit, 0);
  CHECK_EQ(gs.board().cell(2, 2).digit, 0);
  gs.redo();
  CHECK(gs.board().cell(1, 1).digit != 0);
}

void testScoreCounters() {
  GameState gs = specGame();
  gs.recordMistake();
  gs.recordMistake();
  gs.recordHint();
  CHECK_EQ(gs.mistakes(), 2);
  CHECK_EQ(gs.hintsUsed(), 1);
  // The counters survive a save/load round trip…
  std::string err;
  auto back = GameState::deserialize(gs.serialize(), &err);
  CHECK(back.has_value());
  if (!back) return;
  CHECK_EQ(back->mistakes(), 2);
  CHECK_EQ(back->hintsUsed(), 1);
  // …and a restart starts a fresh attempt.
  gs.restart();
  CHECK_EQ(gs.mistakes(), 0);
  CHECK_EQ(gs.hintsUsed(), 0);
}

void testHelperFilledDigits() {
  // Digits filled by a helper feature carry a flag the page shows in a
  // different colour; player entry, undo/redo, restart and save/load all
  // keep it honest.
  GameState gs = specGame();
  int idx = gs.board().index(1, 1);
  CHECK(gs.setDigit(1, 1, 1, true));
  CHECK_EQ((int)gs.helperFlags()[static_cast<size_t>(idx)], 1);
  gs.undo();
  CHECK_EQ((int)gs.helperFlags()[static_cast<size_t>(idx)], 0);
  gs.redo();
  CHECK_EQ((int)gs.helperFlags()[static_cast<size_t>(idx)], 1);
  // The player typing over the same cell clears the helper mark.
  CHECK(gs.setDigit(1, 1, 1));
  CHECK_EQ((int)gs.helperFlags()[static_cast<size_t>(idx)], 0);
  // A batch move (solve button style) carries its own flags.
  kakuro::CellChange ch;
  ch.cell = gs.board().index(1, 2);
  ch.newDigit = 2;
  ch.newHelper = 1;
  CHECK(gs.applyChanges({ch}));
  CHECK_EQ((int)gs.helperFlags()[static_cast<size_t>(gs.board().index(1, 2))],
           1);
  // Restart clears every flag.
  gs.restart();
  CHECK_EQ((int)gs.helperFlags()[static_cast<size_t>(idx)], 0);
  CHECK_EQ((int)gs.helperFlags()[static_cast<size_t>(gs.board().index(1, 2))],
           0);
  // Save/load keeps the flags; a save naming a cell that does not
  // exist is rejected like any other bad line.
  GameState gs2 = specGame();
  gs2.setDigit(1, 1, 1, true);
  std::string err;
  auto back = GameState::deserialize(gs2.serialize(), &err);
  CHECK_MSG(back.has_value(), err);
  if (!back) return;
  CHECK_EQ((int)back->helperFlags()[static_cast<size_t>(idx)], 1);
  CHECK(gs2.serialize().find("H ") != std::string::npos);
  std::string bad;
  std::istringstream src(gs2.serialize());
  std::string line;
  while (std::getline(src, line)) {
    if (line.rfind("H ", 0) == 0) line = "H 999999";
    bad += line + "\n";
  }
  CHECK_MSG(!GameState::deserialize(bad, &err).has_value(),
            "an H line naming a missing cell must be rejected");
}

void testLazyAssist() {
  // Lazy: after a digit the player typed, the digits that are now
  // forced join the same move — one Undo reverts the lot.
  GameState gs = specGame();
  gs.setAssistMode(kakuro::AssistMode::Lazy);
  const int i11 = gs.board().index(1, 1);
  const int i12 = gs.board().index(1, 2);
  const int i21 = gs.board().index(2, 1);
  CHECK(gs.setDigit(1, 1, 1));
  // The forced fills: (1,2)=2 (across 3 fits only 1+2), (2,1)=3
  // (down 4 fits only 1+3).
  CHECK_EQ(gs.board().cell(1, 2).digit, 2);
  CHECK_EQ(gs.board().cell(2, 1).digit, 3);
  // Helper tint on the fills, none on the typed cell.
  CHECK_EQ((int)gs.helperFlags()[static_cast<size_t>(i12)], 1);
  CHECK_EQ((int)gs.helperFlags()[static_cast<size_t>(i21)], 1);
  CHECK_EQ((int)gs.helperFlags()[static_cast<size_t>(i11)], 0);
  // One move, not three.
  CHECK_EQ(gs.moveCount(), 1u);
  // No chain reaction: (2,2) stays empty even though filling the
  // forced cells would force it.
  CHECK_EQ(gs.board().cell(2, 2).digit, 0);
  // One Undo reverts the whole batch...
  gs.undo();
  CHECK_EQ(gs.board().cell(1, 1).digit, 0);
  CHECK_EQ(gs.board().cell(1, 2).digit, 0);
  CHECK_EQ(gs.board().cell(2, 1).digit, 0);
  CHECK_EQ((int)gs.helperFlags()[static_cast<size_t>(i12)], 0);
  // ...and Redo brings it back.
  gs.redo();
  CHECK_EQ(gs.board().cell(1, 2).digit, 2);
  CHECK_EQ(gs.board().cell(2, 1).digit, 3);
  // A helper fill never triggers the assist.
  GameState gs2 = specGame();
  gs2.setAssistMode(kakuro::AssistMode::Lazy);
  CHECK(gs2.setDigit(1, 1, 1, true));
  CHECK_EQ(gs2.board().cell(1, 2).digit, 0);
  // Clearing never triggers it either.
  GameState gs3 = specGame();
  gs3.setAssistMode(kakuro::AssistMode::Lazy);
  CHECK(gs3.setDigit(1, 1, 1));
  CHECK(gs3.setDigit(1, 1, 0));
  CHECK_EQ(gs3.board().cell(1, 1).digit, 0);
  CHECK_EQ(gs3.board().cell(1, 2).digit, 2);  // the earlier fill stays
  // In try mode the assist stays out of the guesses.
  GameState gs4 = specGame();
  gs4.setAssistMode(kakuro::AssistMode::Lazy);
  gs4.setTryMode(true);
  CHECK(gs4.setTryDigit(1, 1, 1));
  CHECK_EQ(gs4.board().cell(1, 2).digit, 0);
}

void testNotesAssistMode() {
  // Notes: after a typed digit, the empty cells of its runs show the
  // digits that can still fit. No digit is filled; one Undo reverts.
  GameState gs = specGame();
  gs.setAssistMode(kakuro::AssistMode::Notes);
  CHECK(gs.setDigit(1, 1, 1));
  CHECK_EQ(gs.board().cell(1, 2).digit, 0);
  CHECK_EQ(gs.board().cell(1, 2).notes, static_cast<uint16_t>(1u << 1));
  CHECK_EQ(gs.board().cell(2, 1).notes, static_cast<uint16_t>(1u << 2));
  CHECK_EQ(gs.moveCount(), 1u);
  gs.undo();
  CHECK_EQ(gs.board().cell(1, 1).digit, 0);
  CHECK_EQ(gs.board().cell(1, 2).notes, 0);
  CHECK_EQ(gs.board().cell(2, 1).notes, 0);
}

void testAssistSettingsSurviveRestart() {
  // Both settings outlive a restart; the guesses do not.
  GameState gs = specGame();
  gs.setAssistMode(kakuro::AssistMode::Lazy);
  gs.setTryMode(true);
  CHECK(gs.setTryDigit(1, 1, 5));
  gs.restart();
  CHECK(gs.assistMode() == kakuro::AssistMode::Lazy);
  CHECK(gs.tryMode());
  CHECK(!gs.hasGuesses());
  CHECK_EQ(gs.board().cell(1, 1).digit, 0);
}

void testTryMode() {
  // Guesses: not undo moves, they remember what Discard must restore,
  // and Keep makes them the player's own digits.
  GameState gs = specGame();
  const int i11 = gs.board().index(1, 1);
  const int i12 = gs.board().index(1, 2);
  gs.setTryMode(true);
  CHECK(gs.setTryDigit(1, 1, 5));
  CHECK_EQ((int)gs.tryFlags()[static_cast<size_t>(i11)], 1);
  CHECK_EQ(gs.board().cell(1, 1).digit, 5);
  CHECK(gs.hasGuesses());
  CHECK_EQ(gs.moveCount(), 0u);
  CHECK(!gs.canUndo());
  // A guess over a committed digit remembers it.
  GameState gs2 = specGame();
  CHECK(gs2.setDigit(1, 1, 2));
  gs2.setTryMode(true);
  CHECK(gs2.setTryDigit(1, 1, 9));
  CHECK(gs2.discardGuesses());
  CHECK_EQ(gs2.board().cell(1, 1).digit, 2);
  // A guess remembers pencil notes too.
  GameState gs3 = specGame();
  CHECK(gs3.toggleNote(1, 1, 4));
  CHECK(gs3.toggleNote(1, 1, 7));
  gs3.setTryMode(true);
  CHECK(gs3.setTryDigit(1, 1, 6));
  CHECK(gs3.discardGuesses());
  CHECK_EQ(gs3.board().cell(1, 1).digit, 0);
  CHECK_EQ(gs3.board().cell(1, 1).notes,
           static_cast<uint16_t>((1u << 3) | (1u << 6)));
  // Keep: the guesses stay, the flags go, and a kept guess is the
  // player's own digit (no helper tint, even over a helper digit).
  GameState gs4 = specGame();
  CHECK(gs4.setDigit(1, 1, 2, true));
  gs4.setTryMode(true);
  CHECK(gs4.setTryDigit(1, 1, 9));
  CHECK(gs4.keepGuesses());
  CHECK_EQ(gs4.board().cell(1, 1).digit, 9);
  CHECK_EQ((int)gs4.tryFlags()[static_cast<size_t>(i11)], 0);
  CHECK_EQ((int)gs4.helperFlags()[static_cast<size_t>(i11)], 0);
  CHECK(!gs4.hasGuesses());
  // Erase drops a single guess and restores what was there.
  GameState gs5 = specGame();
  gs5.setTryMode(true);
  CHECK(gs5.setTryDigit(1, 1, 5));
  CHECK(gs5.clearGuessAt(1, 1));
  CHECK_EQ(gs5.board().cell(1, 1).digit, 0);
  CHECK(!gs5.hasGuesses());
  CHECK(!gs5.clearGuessAt(1, 1));
  // Changing a guess again just changes it (one snapshot per cell).
  GameState gs6 = specGame();
  gs6.setTryMode(true);
  CHECK(gs6.setTryDigit(1, 1, 5));
  CHECK(gs6.setTryDigit(1, 1, 7));
  CHECK(gs6.discardGuesses());
  CHECK_EQ(gs6.board().cell(1, 1).digit, 0);
  // Undo does not touch guesses: the committed move reverts, the guess
  // stays where it is.
  GameState gs7 = specGame();
  CHECK(gs7.setDigit(1, 1, 2));
  gs7.setTryMode(true);
  CHECK(gs7.setTryDigit(1, 2, 5));
  gs7.undo();
  CHECK_EQ(gs7.board().cell(1, 1).digit, 0);
  CHECK_EQ(gs7.board().cell(1, 2).digit, 5);
  CHECK_EQ((int)gs7.tryFlags()[static_cast<size_t>(i12)], 1);
  // Invalid input.
  GameState gs8 = specGame();
  CHECK(!gs8.setTryDigit(0, 0, 5));
  CHECK(!gs8.setTryDigit(1, 1, 0));
  CHECK(!gs8.setTryDigit(1, 1, 10));
}

void testWinUsedLazy() {
  // A 4x4 puzzle whose last cells are filled by the Lazy batch, so the
  // win message can say Lazy was used. Clues: down 10/13/22 above the
  // three columns, across 13/12/20 left of the three rows. With the
  // fill 2 4 7 / 5 1 6 / 3 8 9 every run fits.
  std::string err;
  auto board = kakuro::parsePuzzleText(
      "# 10\\ 13\\ 22\\\n\\13 . . .\n\\12 . . .\n\\20 . . .\n", &err);
  CHECK_MSG(board.has_value(), err);
  if (!board) return;
  GameState gs(*board);
  gs.setAssistMode(kakuro::AssistMode::Lazy);
  CHECK(gs.setDigit(1, 1, 2));  // (1,1): forces nothing
  CHECK(gs.setDigit(2, 2, 1));  // (2,2): forces nothing
  CHECK(gs.setDigit(2, 3, 6));  // (2,3): forces (2,1)=5 and (1,3)=7
  CHECK(gs.setDigit(3, 1, 3));  // (3,1): forces (3,3)=9
  CHECK_EQ(gs.board().cell(2, 1).digit, 5);
  CHECK_EQ((int)gs.helperFlags()[static_cast<size_t>(gs.board().index(2, 1))],
           1);  // the forced fill carries the helper tint
  CHECK(!gs.won());
  CHECK(!gs.winUsedLazy());
  CHECK_EQ(gs.board().cell(1, 2).digit, 0);  // the cell to type is open
  // Typing (1,2)=4 forces the last empty cell (3,2)=8: the batch wins.
  CHECK(gs.setDigit(1, 2, 4));
  CHECK(gs.won());
  CHECK(gs.winUsedLazy());
}

void testSaveLoadTryMode() {
  // A mid-play refresh keeps Try mode, the guesses and their snapshots
  // (Discard after a reload restores exactly), and the assist setting.
  GameState gs = specGame();
  gs.setAssistMode(kakuro::AssistMode::Lazy);
  gs.setTryMode(true);
  CHECK(gs.setDigit(1, 1, 2));           // a committed digit
  CHECK(gs.toggleNote(1, 2, 5));         // notes on an empty cell
  CHECK(gs.setTryDigit(1, 2, 7));        // a guess over those notes
  std::string data = gs.serialize();
  std::string err;
  auto back = GameState::deserialize(data, &err);
  CHECK_MSG(back.has_value(), err);
  if (!back) return;
  CHECK(back->tryMode());
  CHECK(back->assistMode() == kakuro::AssistMode::Lazy);
  CHECK(back->hasGuesses());
  CHECK_EQ(back->board().cell(1, 1).digit, 2);
  CHECK_EQ(back->board().cell(1, 2).digit, 7);
  CHECK(back->discardGuesses());
  CHECK_EQ(back->board().cell(1, 2).digit, 0);
  CHECK_EQ(back->board().cell(1, 2).notes, static_cast<uint16_t>(1u << 4));
  CHECK(!back->hasGuesses());
  // An older save without the TRY/ASSIST lines still loads: the two
  // settings start at their defaults.
  std::istringstream src(data);
  std::string line, older;
  while (std::getline(src, line)) {
    if (line.rfind("TRY ", 0) == 0 || line.rfind("ASSIST ", 0) == 0) continue;
    older += line + "\n";
  }
  auto legacy = GameState::deserialize(older, &err);
  CHECK_MSG(legacy.has_value(), err);
  if (!legacy) return;
  CHECK(!legacy->tryMode());
  CHECK(legacy->assistMode() == kakuro::AssistMode::Classic);
  // A save naming an unknown assist mode is rejected like any bad line.
  const std::string badAssist =
      data.replace(data.find("ASSIST Lazy"), 11, "ASSIST turbo");
  CHECK_MSG(!GameState::deserialize(badAssist, &err).has_value(),
            "an unknown assist mode must be rejected");
}

void testSaveLoadRoundTrip() {
  GameState gs = specGame();
  gs.setDigit(1, 1, 1);
  gs.toggleNote(1, 2, 5);
  gs.toggleNote(1, 2, 8);
  gs.addElapsedMs(42000);
  gs.setRevealed(false);
  std::string data = gs.serialize();
  std::string err;
  auto loaded = GameState::deserialize(data, &err);
  CHECK_MSG(loaded.has_value(), err);
  if (!loaded.has_value()) return;
  CHECK_EQ(loaded->board().cell(1, 1).digit, 1);
  CHECK_EQ(loaded->board().cell(1, 2).notes, static_cast<uint16_t>((1u << 4) | (1u << 7)));
  CHECK_EQ(loaded->elapsedMs(), 42000);
  CHECK(!loaded->revealed());
  // Puzzle clues survive.
  CHECK_EQ(loaded->puzzle().cell(0, 1).clueDown, 4);
  CHECK_EQ(loaded->puzzle().cell(2, 0).clueAcross, 4);
  // Undo history is not part of a save.
  CHECK(!loaded->canUndo());
  CHECK_EQ(loaded->moveCount(), 0u);
}

void testSaveLoadInvalid() {
  std::string err;
  CHECK(!GameState::deserialize("", &err).has_value());
  CHECK(!GameState::deserialize("garbage\n", &err).has_value());
  CHECK(!GameState::deserialize("KAKURO1\nPUZZLE\nnot a puzzle\nENDPUZZLE\n", &err).has_value());
  // Cell out of range.
  GameState gs = specGame();
  std::string data = gs.serialize();
  // Append a D line pointing past the grid.
  data += "D 999 5\n";
  CHECK(!GameState::deserialize(data, &err).has_value());
}

}  // namespace

int main() {
  tf::currentSuite() = "game state tests";
  RUN_TEST(testSetDigit);
  RUN_TEST(testNotes);
  RUN_TEST(testDigitClearsNotesInOneMove);
  RUN_TEST(testUndoRedo);
  RUN_TEST(testRedoTruncatedByNewMove);
  RUN_TEST(testRestart);
  RUN_TEST(testTimer);
  RUN_TEST(testWinAndWinTime);
  RUN_TEST(testRevealedDoesNotCountAsWin);
  RUN_TEST(testBatchMoveIsOneUndo);
  RUN_TEST(testScoreCounters);
  RUN_TEST(testHelperFilledDigits);
  RUN_TEST(testLazyAssist);
  RUN_TEST(testNotesAssistMode);
  RUN_TEST(testAssistSettingsSurviveRestart);
  RUN_TEST(testTryMode);
  RUN_TEST(testWinUsedLazy);
  RUN_TEST(testSaveLoadTryMode);
  RUN_TEST(testSaveLoadRoundTrip);
  RUN_TEST(testSaveLoadInvalid);
  return tf::summary();
}