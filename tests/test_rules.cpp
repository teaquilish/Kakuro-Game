// Tests for digit combinations and the Kakuro rules.
#include <algorithm>
#include <string>

#include "core/combinations.h"
#include "core/parser.h"
#include "core/rules.h"
#include "test_framework.h"

using kakuro::Board;
using kakuro::RunStatus;

namespace {

// The spec's unique-solution puzzle: row 1 = 1 2, row 2 = 3 1.
Board specBoard() {
  std::string err;
  auto board = kakuro::parsePuzzleText("# 4\\ 3\\\n\\3 . .\n\\4 . .\n", &err);
  if (!board) {
    std::cerr << "specBoard failed: " << err << "\n";
    return Board{};
  }
  return *board;
}

void testCombination23in3() {
  // Spec check: 23 in 3 cells is only {6,8,9}.
  const auto& masks = kakuro::combinationsFor(23, 3);
  CHECK_EQ(masks.size(), 1u);
  if (masks.size() != 1) return;
  CHECK_EQ(kakuro::maskToString(masks[0]), std::string("6,8,9"));
}

void testCombination16in2() {
  // Spec check: 16 in 2 cells is only {7,9}.
  const auto& masks = kakuro::combinationsFor(16, 2);
  CHECK_EQ(masks.size(), 1u);
  if (masks.size() != 1) return;
  CHECK_EQ(kakuro::maskToString(masks[0]), std::string("7,9"));
}

void testCombination4in2() {
  // Spec check: 4 in 2 cells is only {1,3}.
  const auto& masks = kakuro::combinationsFor(4, 2);
  CHECK_EQ(masks.size(), 1u);
  if (masks.size() != 1) return;
  CHECK_EQ(kakuro::maskToString(masks[0]), std::string("1,3"));
}

void testCombination45in9() {
  // Spec check: 45 in 9 cells uses all digits 1..9.
  const auto& masks = kakuro::combinationsFor(45, 9);
  CHECK_EQ(masks.size(), 1u);
  if (masks.size() != 1) return;
  CHECK_EQ(masks[0], static_cast<uint16_t>(0x1FF));
  CHECK_EQ(kakuro::maskSum(masks[0]), 45);
  CHECK_EQ(kakuro::maskPopcount(masks[0]), 9);
}

void testCombinationSanity() {
  // 3 in 2 cells: {1,2} only.
  CHECK_EQ(kakuro::maskToString(kakuro::combinationsFor(3, 2)[0]), std::string("1,2"));
  // 17 in 2 cells: {8,9} only.
  CHECK_EQ(kakuro::maskToString(kakuro::combinationsFor(17, 2)[0]), std::string("8,9"));
  // Impossible sums have no combinations.
  CHECK(!kakuro::combinationExists(2, 2));
  CHECK(!kakuro::combinationExists(40, 3));
  CHECK(!kakuro::combinationExists(46, 9));
  CHECK(kakuro::combinationsFor(2, 2).empty());
  // 6 in 3 cells: {1,2,3} only.
  CHECK_EQ(kakuro::maskToString(kakuro::combinationsFor(6, 3)[0]), std::string("1,2,3"));
  // Total number of combinations of size 2..9 over 1..9 is 502.
  int total = 0;
  for (int len = 2; len <= 9; ++len) {
    for (int sum = 3; sum <= 45; ++sum) {
      total += static_cast<int>(kakuro::combinationsFor(sum, len).size());
    }
  }
  CHECK_EQ(total, 502);
}

void testAllowedDigitsForRun() {
  // Empty run 23/3: only 6,8,9 possible.
  CHECK_EQ(kakuro::maskToString(kakuro::allowedDigitsForRun(23, 3, 0)),
           std::string("6,8,9"));
  // 6 already placed: remaining two cells must be 8,9; union still lists 6.
  uint16_t usedSix = static_cast<uint16_t>(1) << 5;
  CHECK_EQ(kakuro::maskToString(kakuro::allowedDigitsForRun(23, 3, usedSix)),
           std::string("6,8,9"));
  // 7 placed in 16/2: the other cell must be 9 (union includes 7 as used).
  uint16_t usedSeven = static_cast<uint16_t>(1) << 6;
  CHECK_EQ(kakuro::maskToString(kakuro::allowedDigitsForRun(16, 2, usedSeven)),
           std::string("7,9"));
  // A used digit that cannot extend to any combination yields nothing new:
  // 8 placed in 16/2 is impossible (9+7=16, 8 cannot be part of it),
  // so no mask contains 8 and sums to 16 in 2 cells.
  uint16_t usedEight = static_cast<uint16_t>(1) << 7;
  CHECK_EQ(kakuro::allowedDigitsForRun(16, 2, usedEight), static_cast<uint16_t>(0));
}

void testMaskHelpers() {
  uint16_t mask = static_cast<uint16_t>((1 << 5) | (1 << 7) | (1 << 8));  // 6,8,9
  CHECK_EQ(kakuro::maskPopcount(mask), 3);
  CHECK_EQ(kakuro::maskSum(mask), 23);
  auto digits = kakuro::maskToDigits(mask);
  CHECK_EQ(digits.size(), 3u);
  if (digits.size() == 3) {
    CHECK_EQ(digits[0], 6);
    CHECK_EQ(digits[1], 8);
    CHECK_EQ(digits[2], 9);
  }
}

void testRunStatusEmptyAndPartial() {
  Board board = specBoard();
  // Across run of row 1: clue 3, cells (1,1),(1,2).
  int runIdx = board.acrossRunOf(1, 1);
  CHECK_EQ(kakuro::runStatus(board, runIdx), RunStatus::Empty);
  board.cell(1, 1).digit = 1;
  CHECK_EQ(kakuro::runStatus(board, runIdx), RunStatus::Partial);
}

void testRunStatusDuplicate() {
  Board board = specBoard();
  int runIdx = board.acrossRunOf(1, 1);  // clue 3
  board.cell(1, 1).digit = 2;
  board.cell(1, 2).digit = 2;
  CHECK_EQ(kakuro::runStatus(board, runIdx), RunStatus::Duplicate);
}

void testRunExplanation() {
  Board board = specBoard();
  board.cell(1, 1).digit = 2;
  board.cell(1, 2).digit = 2;
  int dupRun = board.acrossRunOf(1, 1);
  CHECK_EQ(kakuro::runExplanation(board, board.runs()[static_cast<size_t>(dupRun)],
                                  RunStatus::Duplicate),
           std::string("Two 2s in the 3-across run; a digit can appear "
                       "only once."));

  board = specBoard();
  board.cell(2, 1).digit = 3;
  board.cell(2, 2).digit = 2;  // 3+2 = 5 > 4
  int largeRun = board.acrossRunOf(2, 1);
  CHECK(kakuro::runExplanation(board, board.runs()[static_cast<size_t>(largeRun)],
                               RunStatus::SumTooLarge)
            .find("already add up to 5, more than the clue") !=
        std::string::npos);

  board = specBoard();
  board.cell(2, 1).digit = 1;
  board.cell(2, 2).digit = 2;  // filled, but 3 != 4
  int wrongRun = board.acrossRunOf(2, 1);
  CHECK(kakuro::runExplanation(board, board.runs()[static_cast<size_t>(wrongRun)],
                               RunStatus::WrongSum)
            .find("adds up to 3, but the clue is 4") != std::string::npos);

  // Not-bad statuses have no explanation.
  board = specBoard();
  board.cell(1, 1).digit = 1;
  int partialRun = board.acrossRunOf(1, 1);
  CHECK_EQ(kakuro::runExplanation(board, board.runs()[static_cast<size_t>(partialRun)],
                                  RunStatus::Partial),
           std::string(""));
}

void testRunStatusSumTooLarge() {
  Board board = specBoard();
  int runIdx = board.acrossRunOf(2, 1);  // clue 4
  board.cell(2, 1).digit = 3;
  board.cell(2, 2).digit = 2;  // 3+2 = 5 > 4
  CHECK_EQ(kakuro::runStatus(board, runIdx), RunStatus::SumTooLarge);
}

void testRunStatusWrongSumAndComplete() {
  Board board = specBoard();
  int runIdx = board.acrossRunOf(2, 1);  // clue 4
  board.cell(2, 1).digit = 1;
  board.cell(2, 2).digit = 2;  // full run, sum 3 != 4
  CHECK_EQ(kakuro::runStatus(board, runIdx), RunStatus::WrongSum);
  board.cell(2, 2).digit = 3;  // 1+3 = 4
  CHECK_EQ(kakuro::runStatus(board, runIdx), RunStatus::Complete);
}

void testPuzzleComplete() {
  Board board = specBoard();
  CHECK(!kakuro::puzzleComplete(board));
  // The unique solution: row 1 = 1 2, row 2 = 3 1.
  board.cell(1, 1).digit = 1;
  board.cell(1, 2).digit = 2;
  board.cell(2, 1).digit = 3;
  board.cell(2, 2).digit = 1;
  CHECK(kakuro::puzzleComplete(board));
  // One wrong digit breaks it.
  board.cell(2, 2).digit = 2;
  CHECK(!kakuro::puzzleComplete(board));
}

void testFlaggedCells() {
  Board board = specBoard();
  // Make the row-1 across run (clue 3) a duplicate; mark nothing else.
  board.cell(1, 1).digit = 1;
  board.cell(1, 2).digit = 1;
  auto flagged = kakuro::flaggedCells(board);
  CHECK_EQ(flagged.size(), 2u);
  if (flagged.size() == 2) {
    CHECK(std::find(flagged.begin(), flagged.end(), board.index(1, 1)) != flagged.end());
    CHECK(std::find(flagged.begin(), flagged.end(), board.index(1, 2)) != flagged.end());
  }
  // A correct partial board flags nothing.
  Board clean = specBoard();
  clean.cell(1, 1).digit = 1;
  CHECK(kakuro::flaggedCells(clean).empty());
}

void testAllRunStatuses() {
  Board board = specBoard();
  auto statuses = kakuro::allRunStatuses(board);
  CHECK_EQ(statuses.size(), board.runs().size());
  for (RunStatus s : statuses) CHECK_EQ(static_cast<int>(s), static_cast<int>(RunStatus::Empty));
}

}  // namespace

int main() {
  tf::currentSuite() = "rules and combinations tests";
  RUN_TEST(testCombination23in3);
  RUN_TEST(testCombination16in2);
  RUN_TEST(testCombination4in2);
  RUN_TEST(testCombination45in9);
  RUN_TEST(testCombinationSanity);
  RUN_TEST(testAllowedDigitsForRun);
  RUN_TEST(testMaskHelpers);
  RUN_TEST(testRunStatusEmptyAndPartial);
  RUN_TEST(testRunStatusDuplicate);
  RUN_TEST(testRunExplanation);
  RUN_TEST(testRunStatusSumTooLarge);
  RUN_TEST(testRunStatusWrongSumAndComplete);
  RUN_TEST(testPuzzleComplete);
  RUN_TEST(testFlaggedCells);
  RUN_TEST(testAllRunStatuses);
  return tf::summary();
}