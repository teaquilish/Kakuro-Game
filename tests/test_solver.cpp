// Tests for the Kakuro solver: unique, multiple, none, and search limit.
#include <string>

#include "core/parser.h"
#include "core/solver.h"
#include "test_framework.h"

using kakuro::Board;
using kakuro::SolveResult;

namespace {

Board parseOrFail(const std::string& text) {
  std::string err;
  auto board = kakuro::parsePuzzleText(text, &err);
  if (!board) std::cerr << "parse failed: " << err << "\n";
  return board.value_or(Board{});
}

void testUniquePuzzle() {
  // Exact spec test case: unique solution, row 1 = 1 2, row 2 = 3 1.
  Board board = parseOrFail("# 4\\ 3\\\n\\3 . .\n\\4 . .\n");
  auto outcome = kakuro::solveBoard(board);
  CHECK_MSG(outcome.result == SolveResult::Unique,
            "expected Unique, got result " + std::to_string(static_cast<int>(outcome.result)));
  CHECK(outcome.nodes > 0);
  CHECK(outcome.solution.has_value());
  if (!outcome.solution.has_value()) return;
  CHECK_EQ(outcome.solution->cell(1, 1).digit, 1);
  CHECK_EQ(outcome.solution->cell(1, 2).digit, 2);
  CHECK_EQ(outcome.solution->cell(2, 1).digit, 3);
  CHECK_EQ(outcome.solution->cell(2, 2).digit, 1);
}

void testMultiplePuzzle() {
  // Exact spec test case: two solutions.
  Board board = parseOrFail("# 3\\ 3\\\n\\3 . .\n\\3 . .\n");
  auto outcome = kakuro::solveBoard(board);
  CHECK_MSG(outcome.result == SolveResult::Multiple,
            "expected Multiple, got result " + std::to_string(static_cast<int>(outcome.result)));
  // The search must stop at two solutions, not enumerate everything.
  CHECK(outcome.nodes < 1000);
}

void testNonePuzzle() {
  // Valid grid, but no assignment can satisfy all four runs.
  Board board = parseOrFail("# 4\\ 4\\\n\\3 . .\n\\3 . .\n");
  auto outcome = kakuro::solveBoard(board);
  CHECK_MSG(outcome.result == SolveResult::None,
            "expected None, got result " + std::to_string(static_cast<int>(outcome.result)));
  CHECK(!outcome.solution.has_value());
}

void testSolvedPositionStaysUnique() {
  // The unique grid with its solution entered: still Unique, same solution.
  Board board = parseOrFail("# 4\\ 3\\\n\\3 . .\n\\4 . .\n");
  board.cell(1, 1).digit = 1;
  board.cell(1, 2).digit = 2;
  board.cell(2, 1).digit = 3;
  board.cell(2, 2).digit = 1;
  auto outcome = kakuro::solveBoard(board);
  CHECK(outcome.result == SolveResult::Unique);
  if (!outcome.solution.has_value()) return;
  CHECK_EQ(outcome.solution->cell(1, 1).digit, 1);
  CHECK_EQ(outcome.solution->cell(2, 2).digit, 1);
}

void testWrongEnteredDigitIsNone() {
  // Entering 2 in both cells of the row-1 run (clue 3) breaks the rules.
  Board board = parseOrFail("# 4\\ 3\\\n\\3 . .\n\\4 . .\n");
  board.cell(1, 1).digit = 2;
  board.cell(1, 2).digit = 2;
  auto outcome = kakuro::solveBoard(board);
  CHECK(outcome.result == SolveResult::None);
}

void testImpossibleEnteredDigitIsNone() {
  // Clue 4 in 2 cells, but a 5 is entered: no combination contains 5.
  Board board = parseOrFail("# 4\\ 3\\\n\\3 . .\n\\4 . .\n");
  board.cell(2, 1).digit = 5;
  auto outcome = kakuro::solveBoard(board);
  CHECK(outcome.result == SolveResult::None);
}

void testPartialEntryKeepsUnique() {
  // One correct digit entered: the puzzle must still solve uniquely.
  Board board = parseOrFail("# 4\\ 3\\\n\\3 . .\n\\4 . .\n");
  board.cell(1, 1).digit = 1;
  auto outcome = kakuro::solveBoard(board);
  CHECK(outcome.result == SolveResult::Unique);
  if (!outcome.solution.has_value()) return;
  CHECK_EQ(outcome.solution->cell(1, 1).digit, 1);
  CHECK_EQ(outcome.solution->cell(1, 2).digit, 2);
  CHECK_EQ(outcome.solution->cell(2, 1).digit, 3);
  CHECK_EQ(outcome.solution->cell(2, 2).digit, 1);
}

void testSilentlyWrongDigitIsNone() {
  // (1,2)=1 breaks no visible rule (row 1 has one digit, sum 3 allows 1),
  // but the position cannot be completed: None, not Unique.
  Board board = parseOrFail("# 4\\ 3\\\n\\3 . .\n\\4 . .\n");
  board.cell(1, 2).digit = 1;
  auto outcome = kakuro::solveBoard(board);
  CHECK_MSG(outcome.result == SolveResult::None,
            "expected None, got result " + std::to_string(static_cast<int>(outcome.result)));
}

void testSearchLimit() {
  // A zero node limit must report Limit, never Unique or None.
  Board board = parseOrFail("# 4\\ 3\\\n\\3 . .\n\\4 . .\n");
  auto outcome = kakuro::solveBoard(board, 0);
  CHECK_MSG(outcome.result == SolveResult::Limit,
            "expected Limit, got result " + std::to_string(static_cast<int>(outcome.result)));
  // A tiny limit on the multiple grid also reports Limit.
  Board multi = parseOrFail("# 3\\ 3\\\n\\3 . .\n\\3 . .\n");
  auto outcome2 = kakuro::solveBoard(multi, 1);
  CHECK_MSG(outcome2.result == SolveResult::Limit,
            "expected Limit, got result " + std::to_string(static_cast<int>(outcome2.result)));
}

void testLimitIsNeverUnique() {
  // Even when a solution exists, hitting the limit mid-search must not
  // produce Unique. Limit 2 stops after the first nodes are explored.
  Board board = parseOrFail("# 4\\ 3\\\n\\3 . .\n\\4 . .\n");
  for (long long limit = 0; limit <= 5; ++limit) {
    auto outcome = kakuro::solveBoard(board, limit);
    int r = static_cast<int>(outcome.result);
    CHECK_MSG(r != static_cast<int>(SolveResult::Unique) || limit > 3,
              "limit " + std::to_string(limit) + " produced Unique");
  }
}

void testSolutionIsValid() {
  // Whatever the solver returns as a solution must satisfy every run:
  // correct sums and no duplicates.
  Board board = parseOrFail("# 4\\ 3\\\n\\3 . .\n\\4 . .\n");
  auto outcome = kakuro::solveBoard(board);
  CHECK(outcome.result == SolveResult::Unique);
  CHECK(outcome.solution.has_value());
  if (!outcome.solution.has_value()) return;
  for (const auto& run : outcome.solution->runs()) {
    int sum = 0;
    uint16_t seen = 0;
    for (int idx : run.cells) {
      int d = outcome.solution->cell(outcome.solution->rowOf(idx),
                                     outcome.solution->colOf(idx)).digit;
      CHECK(d >= 1 && d <= 9);
      CHECK_EQ(seen & (1 << (d - 1)), 0);  // no duplicates
      seen |= static_cast<uint16_t>(1) << (d - 1);
      sum += d;
    }
    CHECK_EQ(sum, run.sum);
  }
}

void testSolverDoesNotMutateInput() {
  Board board = parseOrFail("# 4\\ 3\\\n\\3 . .\n\\4 . .\n");
  Board before = board;
  auto outcome = kakuro::solveBoard(board);
  CHECK(outcome.result == SolveResult::Unique);
  // Input board must be untouched.
  for (int r = 0; r < board.rows(); ++r) {
    for (int c = 0; c < board.cols(); ++c) {
      CHECK_EQ(board.cell(r, c).digit, before.cell(r, c).digit);
      CHECK_EQ(static_cast<int>(board.cell(r, c).kind),
               static_cast<int>(before.cell(r, c).kind));
    }
  }
}

}  // namespace

int main() {
  tf::currentSuite() = "solver tests";
  RUN_TEST(testUniquePuzzle);
  RUN_TEST(testMultiplePuzzle);
  RUN_TEST(testNonePuzzle);
  RUN_TEST(testSolvedPositionStaysUnique);
  RUN_TEST(testPartialEntryKeepsUnique);
  RUN_TEST(testSilentlyWrongDigitIsNone);
  RUN_TEST(testWrongEnteredDigitIsNone);
  RUN_TEST(testImpossibleEnteredDigitIsNone);
  RUN_TEST(testSearchLimit);
  RUN_TEST(testLimitIsNeverUnique);
  RUN_TEST(testSolutionIsValid);
  RUN_TEST(testSolverDoesNotMutateInput);
  return tf::summary();
}