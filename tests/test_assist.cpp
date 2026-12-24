// Tests for the assist rules (item 6): what Lazy and Notes do right
// after the player types a digit. The puzzles are the spec's small ones;
// flat indices of "# 4\ 3\ / \3 . . / \4 . .": (1,1)=4, (1,2)=5,
// (2,1)=7, (2,2)=8.
#include <cstdint>
#include <iostream>
#include <string>

#include "core/assist.h"
#include "core/parser.h"
#include "test_framework.h"

using kakuro::AssistMode;
using kakuro::Board;

namespace {

Board specBoard() {
  std::string err;
  auto board = kakuro::parsePuzzleText("# 4\\ 3\\\n\\3 . .\n\\4 . .\n", &err);
  if (!board) std::cerr << "parse failed: " << err << "\n";
  return board.value_or(Board(1, 1));
}

void testModeNames() {
  CHECK_EQ(std::string(kakuro::assistModeName(AssistMode::Classic)),
           std::string("Classic"));
  CHECK_EQ(std::string(kakuro::assistModeName(AssistMode::Notes)),
           std::string("Notes"));
  CHECK_EQ(std::string(kakuro::assistModeName(AssistMode::Lazy)),
           std::string("Lazy"));
  AssistMode m = AssistMode::Notes;
  CHECK(kakuro::parseAssistMode("classic", &m));
  CHECK(m == AssistMode::Classic);
  CHECK(kakuro::parseAssistMode("NOTES", &m));  // case-insensitive
  CHECK(m == AssistMode::Notes);
  CHECK(kakuro::parseAssistMode("Lazy", &m));
  CHECK(m == AssistMode::Lazy);
  CHECK(!kakuro::parseAssistMode("turbo", &m));
  CHECK(!kakuro::parseAssistMode("", &m));
  CHECK(!kakuro::parseAssistMode("lazy", nullptr));  // no crash
}

void testForcedFills() {
  Board board = specBoard();
  // Type 1 at (1,1): the across run (sum 3, two cells) only fits {1,2},
  // so (1,2) is forced to 2; the down run (sum 4) only fits {1,3}, so
  // (2,1) is forced to 3. Each forced cell's other run allows the digit.
  board.cell(1, 1).digit = 1;
  auto fills = kakuro::forcedFillsAfter(board, 4);
  CHECK_EQ(fills.size(), 2u);
  if (fills.size() != 2) return;
  // Ascending cell index: (1,2)=5 then (2,1)=7.
  CHECK_EQ(fills[0].cell, 5);
  CHECK_EQ(fills[0].digit, 2);
  CHECK_EQ(fills[1].cell, 7);
  CHECK_EQ(fills[1].digit, 3);
}

void testForcedFillsNoChain() {
  Board board = specBoard();
  // Type 2 at (1,2): it forces (1,1)=1 (across) and (2,2)=1 (down).
  // Filling (1,1)=1 would then force (2,1)=3 — a chain reaction. The
  // fills must not look at each other: (2,1) is in no run through
  // (1,2), so it must not appear.
  board.cell(1, 2).digit = 2;
  auto fills = kakuro::forcedFillsAfter(board, 5);
  CHECK_EQ(fills.size(), 2u);
  if (fills.size() != 2) return;
  CHECK_EQ(fills[0].cell, 4);
  CHECK_EQ(fills[0].digit, 1);
  CHECK_EQ(fills[1].cell, 8);
  CHECK_EQ(fills[1].digit, 1);
}

void testForcedFillsBrokenRun() {
  Board board = specBoard();
  // Two 1s in the across run (sum 3): broken, so it forces nothing.
  // The only affected cell is (2,2): its down run allows {2}, but its
  // across run allows {1,3} — the intersection is empty. Nothing is
  // forced while a run is broken or contradicted.
  board.cell(1, 1).digit = 1;
  board.cell(1, 2).digit = 1;
  CHECK_EQ(kakuro::forcedFillsAfter(board, 5).size(), 0u);
}

void testForcedFillsInvalidCell() {
  Board board = specBoard();
  CHECK_EQ(kakuro::forcedFillsAfter(board, -1).size(), 0u);
  CHECK_EQ(kakuro::forcedFillsAfter(board, 99).size(), 0u);
  CHECK_EQ(kakuro::forcedFillsAfter(board, 0).size(), 0u);  // clue-less black
}

void testNotesAssist() {
  Board board = specBoard();
  // Empty board, runs through (1,1): (1,2) can be 1 or 2 (both its runs
  // allow both), (2,1) can be 1 or 3.
  auto notes = kakuro::notesAssistAfter(board, 4);
  CHECK_EQ(notes.size(), 2u);
  if (notes.size() != 2) return;
  CHECK_EQ(notes[0].cell, 5);
  CHECK_EQ(notes[0].mask, static_cast<uint16_t>((1u << 0) | (1u << 1)));
  CHECK_EQ(notes[1].cell, 7);
  CHECK_EQ(notes[1].mask, static_cast<uint16_t>((1u << 0) | (1u << 2)));
  // After 1 at (1,1): (1,2) narrows to {2}, (2,1) to {3}.
  board.cell(1, 1).digit = 1;
  notes = kakuro::notesAssistAfter(board, 4);
  CHECK_EQ(notes.size(), 2u);
  if (notes.size() != 2) return;
  CHECK_EQ(notes[0].mask, static_cast<uint16_t>(1u << 1));
  CHECK_EQ(notes[1].mask, static_cast<uint16_t>(1u << 2));
}

void testNotesAssistBrokenRun() {
  Board board = specBoard();
  // Broken across run: (2,2) is next to it, and its down run alone
  // would allow {2} — but the intersection with the broken run is
  // empty, so it gets no notes at all.
  board.cell(1, 1).digit = 1;
  board.cell(1, 2).digit = 1;
  CHECK_EQ(kakuro::notesAssistAfter(board, 5).size(), 0u);
}

}  // namespace

int main() {
  tf::currentSuite() = "assist tests";
  RUN_TEST(testModeNames);
  RUN_TEST(testForcedFills);
  RUN_TEST(testForcedFillsNoChain);
  RUN_TEST(testForcedFillsBrokenRun);
  RUN_TEST(testForcedFillsInvalidCell);
  RUN_TEST(testNotesAssist);
  RUN_TEST(testNotesAssistBrokenRun);
  return tf::summary();
}
