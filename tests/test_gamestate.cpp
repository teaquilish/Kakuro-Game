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
  RUN_TEST(testSaveLoadRoundTrip);
  RUN_TEST(testSaveLoadInvalid);
  return tf::summary();
}