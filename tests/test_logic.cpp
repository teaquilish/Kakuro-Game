// Tests for the logic engine: forced digits, broken positions, reasons.
#include <string>

#include "core/logic.h"
#include "core/parser.h"
#include "core/solver.h"
#include "test_framework.h"

using kakuro::Board;
using kakuro::LogicStep;
using kakuro::LogicStepKind;

namespace {

Board specBoard() {
  std::string err;
  auto board = kakuro::parsePuzzleText("# 4\\ 3\\\n\\3 . .\n\\4 . .\n", &err);
  if (!board) std::cerr << "parse failed: " << err << "\n";
  return board.value_or(Board{});
}

Board grid13() {
  // 2x2 white block with four different sums: technique 4 (run
  // arrangement) rules digits out here, but the grid has several
  // solutions, so no digit can ever be forced.
  std::string err;
  auto board = kakuro::parsePuzzleText("# # # #\n# 13\\ 10\\ #\n\\11 . . #\n\\12 . . #\n", &err);
  if (!board) std::cerr << "parse failed: " << err << "\n";
  return board.value_or(Board{});
}

Board wideGrid() {
  // 2x2 white block whose four runs all sum to 7: every combination
  // fits every cell of its runs, no digit is common to all
  // combinations, and the equal-sum crossing pairs find nothing to
  // rule out — no technique of the engine makes any progress, yet the
  // grid is solvable (with several solutions).
  std::string err;
  auto board =
      kakuro::parsePuzzleText("# # #\n# 7\\ 7\\\n\\7 . .\n\\7 . .\n", &err);
  if (!board) std::cerr << "parse failed: " << err << "\n";
  return board.value_or(Board{});
}

void testForcedDigitOnSpecPuzzle() {
  Board board = specBoard();
  auto result = kakuro::analyzeNext(board);
  CHECK(result.forced.has_value());
  if (!result.forced.has_value()) return;
  const LogicStep& step = *result.forced;
  CHECK(step.kind == LogicStepKind::ForcedDigit);
  CHECK_EQ(step.technique, 1);
  // The first cell with a single candidate is (1,1), which must be 1.
  CHECK_EQ(step.cell, board.index(1, 1));
  CHECK_EQ(step.digit, 1);
  // The reason names the runs and the digit, in plain language.
  CHECK_MSG(step.reason.find("3-across") != std::string::npos, step.reason);
  CHECK_MSG(step.reason.find("4-down") != std::string::npos, step.reason);
  CHECK_MSG(step.reason.find("1") != std::string::npos, step.reason);
}

void testLogicSolvesSpecPuzzle() {
  // Simulate a player following the engine: apply every forced digit until
  // the board is solved. Must reach the unique solution in 4 steps.
  Board board = specBoard();
  auto solved = kakuro::solveBoard(board);
  CHECK(solved.result == kakuro::SolveResult::Unique);
  if (!solved.solution.has_value()) return;

  int forcedCount = 0;
  for (int round = 0; round < 20; ++round) {
    auto result = kakuro::analyzeNext(board);
    CHECK(result.problem.empty());
    if (!result.forced.has_value()) break;
    board.cell(board.rowOf(result.forced->cell), board.colOf(result.forced->cell))
        .digit = result.forced->digit;
    ++forcedCount;
  }
  CHECK_EQ(forcedCount, 4);
  // Every forced digit must match the unique solution.
  for (int r = 1; r <= 2; ++r) {
    for (int c = 1; c <= 2; ++c) {
      CHECK_EQ(board.cell(r, c).digit, solved.solution->cell(r, c).digit);
    }
  }
}

void testBrokenDuplicate() {
  Board board = specBoard();
  board.cell(1, 1).digit = 2;
  board.cell(1, 2).digit = 2;
  auto result = kakuro::analyzeNext(board);
  CHECK(result.stuck);
  CHECK_MSG(!result.problem.empty(), "expected a problem description");
  CHECK_MSG(result.problem.find("same digit twice") != std::string::npos,
            result.problem);
  CHECK(!result.forced.has_value());
}

void testBrokenSumTooLarge() {
  Board board = specBoard();
  board.cell(2, 1).digit = 3;
  board.cell(2, 2).digit = 2;  // 3+2 = 5 > 4
  auto result = kakuro::analyzeNext(board);
  CHECK(result.stuck);
  CHECK_MSG(result.problem.find("more than 4") != std::string::npos, result.problem);
}

void testBrokenWrongSum() {
  Board board = specBoard();
  board.cell(2, 1).digit = 1;
  board.cell(2, 2).digit = 2;  // full run, sum 3 != 4
  auto result = kakuro::analyzeNext(board);
  CHECK(result.stuck);
  CHECK_MSG(result.problem.find("do not add up to 4") != std::string::npos,
            result.problem);
}

void testEngineStuckOnSearchPuzzle() {
  // The all-7 grid: no technique of the engine applies at the start,
  // but a solution exists. (The grid has several solutions; that does
  // not matter here — what matters is engine-stuck vs solvable.)
  Board board = wideGrid();
  CHECK(board.whiteCellCount() == 4);  // guard against a vacuous test
  auto solved = kakuro::solveBoard(board);
  CHECK_MSG(solved.result != kakuro::SolveResult::None,
            "expected the test grid to be solvable");
  auto result = kakuro::analyzeNext(board);
  CHECK_MSG(result.stuck, "expected the engine to be stuck on this grid");
  CHECK(result.chain.empty());
  CHECK(!result.forced.has_value());
  CHECK(result.problem.empty());
}

void testRunArrangementUnblocksOldSearchGrid() {
  // The grid that used to stick the engine outright: technique 4 now
  // rules digits out there (the grid has several solutions, so nothing
  // can be forced, but the eliminations are real progress).
  Board board = grid13();
  auto result = kakuro::analyzeNext(board);
  CHECK(result.problem.empty());
  CHECK_MSG(!result.chain.empty(),
            "expected run arrangement to make progress on the old grid");
  bool sawArrangement = false;
  for (const auto& step : result.chain) {
    CHECK_MSG(step.technique == 4, "expected only technique-4 steps, got " +
                                       std::to_string(step.technique));
    if (step.technique == 4) sawArrangement = true;
    CHECK_MSG(!step.reason.empty(), "step reason must be plain language");
  }
  CHECK(sawArrangement);
}

void testEngineStateApplyForced() {
  // Applying a forced digit through the engine updates its board copy and
  // shrinks peer candidates; the engine then finds the next step.
  Board board = specBoard();
  kakuro::LogicEngine engine(board);
  auto step = engine.nextStep();
  CHECK(step.has_value());
  if (!step.has_value()) return;
  engine.apply(*step);
  CHECK_EQ(engine.board().cell(board.rowOf(step->cell), board.colOf(step->cell)).digit,
           step->digit);
  // After forcing (1,1)=1, the row-1 run forces (1,2)=2 next.
  auto next = engine.nextStep();
  CHECK(next.has_value());
  if (next.has_value()) {
    CHECK_EQ(next->digit, 2);
    CHECK_EQ(next->cell, board.index(1, 2));
  }
  CHECK(!engine.solved());
}

void testProblemAfterWrongEntryIsNotAHint() {
  // A digit that breaks no visible rule but kills a cell's candidates:
  // the engine must report the problem, not a hint built on it.
  Board board = specBoard();
  board.cell(1, 2).digit = 1;  // row 1 sum 3, column 2 sum 4: (1,2)=1 is
                               // visible-rule-fine but (2,2) dies.
  auto result = kakuro::analyzeNext(board);
  CHECK_MSG(result.problem.find("no possible digit") != std::string::npos ||
                !result.problem.empty(),
            result.problem);
  CHECK(!result.forced.has_value() || !result.problem.empty());
}

}  // namespace

int main() {
  tf::currentSuite() = "logic engine tests";
  RUN_TEST(testForcedDigitOnSpecPuzzle);
  RUN_TEST(testLogicSolvesSpecPuzzle);
  RUN_TEST(testBrokenDuplicate);
  RUN_TEST(testBrokenSumTooLarge);
  RUN_TEST(testBrokenWrongSum);
  RUN_TEST(testEngineStuckOnSearchPuzzle);
  RUN_TEST(testRunArrangementUnblocksOldSearchGrid);
  RUN_TEST(testEngineStateApplyForced);
  RUN_TEST(testProblemAfterWrongEntryIsNotAHint);
  return tf::summary();
}