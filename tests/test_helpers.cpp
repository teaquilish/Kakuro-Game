// Tests for hints, position check, solve, step-by-step solve, auto notes
// and the difficulty analyzer.
#include <string>

#include "core/analyzer.h"
#include "core/helpers.h"
#include "core/parser.h"
#include "core/rules.h"
#include "test_framework.h"

using kakuro::Board;
using kakuro::GameState;
using kakuro::PositionVerdict;

namespace {

GameState specGame() {
  std::string err;
  auto board = kakuro::parsePuzzleText("# 4\\ 3\\\n\\3 . .\n\\4 . .\n", &err);
  if (!board) std::cerr << "parse failed: " << err << "\n";
  return GameState(*board);
}

Board grid13() {
  std::string err;
  auto board = kakuro::parsePuzzleText("# # # #\n# 13\\ 10\\ #\n\\11 . . #\n\\12 . . #\n", &err);
  if (!board) std::cerr << "parse failed: " << err << "\n";
  return board.value_or(Board{});
}

void testHintLevel1PointsWithoutSpoiling() {
  GameState gs = specGame();
  auto hint = kakuro::giveHint(gs, 1);
  CHECK_MSG(hint.ok, hint.message);
  CHECK(!hint.cells.empty());
  // Level 1 must not reveal the digit.
  CHECK_MSG(hint.message.find("only digit") == std::string::npos, hint.message);
  CHECK_MSG(hint.message.find("is 1") == std::string::npos, hint.message);
  // Nothing was filled in.
  CHECK_EQ(gs.board().cell(1, 1).digit, 0);
}

void testHintLevel2Explains() {
  GameState gs = specGame();
  auto hint = kakuro::giveHint(gs, 2);
  CHECK_MSG(hint.ok, hint.message);
  // The spec-style plain-language reason must appear.
  CHECK_MSG(hint.message.find("3-across") != std::string::npos, hint.message);
  CHECK_MSG(hint.message.find("so it is 1") != std::string::npos, hint.message);
  CHECK(!hint.cells.empty());
}

void testHintLevel3FillsUndoably() {
  GameState gs = specGame();
  auto hint = kakuro::giveHint(gs, 3);
  CHECK_MSG(hint.ok, hint.message);
  CHECK_EQ(hint.fillDigit, 1);
  CHECK_EQ(gs.board().cell(1, 1).digit, 1);
  // The fill is a normal move: undo removes it.
  gs.undo();
  CHECK_EQ(gs.board().cell(1, 1).digit, 0);
}

void testHintOnMistakenBoard() {
  GameState gs = specGame();
  gs.setDigit(1, 1, 2);
  gs.setDigit(1, 2, 2);  // duplicate in the 3-across run
  for (int level = 1; level <= 3; ++level) {
    auto hint = kakuro::giveHint(gs, level);
    CHECK_MSG(!hint.ok, "level " + std::to_string(level) + " gave a hint");
    CHECK_MSG(hint.message.find("mistake") != std::string::npos, hint.message);
  }
}

void testHintOnUnsolvablePosition() {
  GameState gs = specGame();
  gs.setDigit(1, 2, 1);  // breaks no visible rule but kills the position
  auto hint = kakuro::giveHint(gs, 2);
  CHECK_MSG(!hint.ok, hint.message);
  // Either the engine spots the dead cell or the solver spots the dead end;
  // both answers say the position is broken and point at Check position.
  bool honest = hint.message.find("mistake") != std::string::npos ||
                hint.message.find("cannot lead to a solution") != std::string::npos;
  CHECK_MSG(honest, hint.message);
}

void testHintWhenEngineStuck() {
  GameState gs = GameState(grid13());
  auto hint = kakuro::giveHint(gs, 1);
  CHECK_MSG(hint.ok, hint.message);
  CHECK_MSG(hint.message.find("No simple rule") != std::string::npos,
            hint.message);
  CHECK(!hint.cells.empty());
  // Level 3 fills a digit from a solution.
  auto hint3 = kakuro::giveHint(gs, 3);
  CHECK_MSG(hint3.ok, hint3.message);
  CHECK(hint3.fillDigit >= 1 && hint3.fillDigit <= 9);
}

void testCheckSolvable() {
  GameState gs = specGame();
  auto check = kakuro::checkPosition(gs, 1);
  CHECK(check.verdict == PositionVerdict::Solvable);
  CHECK_MSG(check.message.find("Still solvable") != std::string::npos,
            check.message);
  // A partially correct position is still solvable.
  GameState gs2 = specGame();
  gs2.setDigit(1, 1, 1);
  auto check2 = kakuro::checkPosition(gs2, 1);
  CHECK(check2.verdict == PositionVerdict::Solvable);
}

void testCheckDeadEndVisible() {
  GameState gs = specGame();
  gs.setDigit(1, 1, 2);
  gs.setDigit(1, 2, 2);  // duplicate
  auto check = kakuro::checkPosition(gs, 2);
  CHECK(check.verdict == PositionVerdict::DeadEnd);
  CHECK_MSG(check.message.find("Dead end") != std::string::npos, check.message);
  CHECK_EQ(check.areaCells.size(), 2u);  // the cells of the bad run
  // Level 3 also names the wrong cells.
  auto check3 = kakuro::checkPosition(gs, 3);
  CHECK_EQ(check3.wrongCells.size(), 2u);
}

void testCheckDeadEndSilent() {
  // (1,2)=1 breaks no visible rule but the position cannot be completed.
  GameState gs = specGame();
  gs.setDigit(1, 2, 1);
  auto check = kakuro::checkPosition(gs, 3);
  CHECK(check.verdict == PositionVerdict::DeadEnd);
  // Blame search must find (1,2) as the wrong cell.
  CHECK_EQ(check.wrongCells.size(), 1u);
  if (check.wrongCells.size() == 1) {
    CHECK_EQ(check.wrongCells[0], gs.board().index(1, 2));
  }
}

void testCheckUncertain() {
  GameState gs = specGame();
  auto check = kakuro::checkPosition(gs, 1, 0);  // zero node limit
  CHECK(check.verdict == PositionVerdict::Uncertain);
  CHECK_MSG(check.message.find("Could not tell") != std::string::npos,
            check.message);
}

void testCheckIgnoresNotes() {
  // Pencil notes must not influence the position check.
  GameState gs = specGame();
  gs.toggleNote(1, 1, 5);
  gs.toggleNote(1, 1, 8);
  auto check = kakuro::checkPosition(gs, 1);
  CHECK(check.verdict == PositionVerdict::Solvable);
}

void testFillSolution() {
  GameState gs = specGame();
  gs.setDigit(1, 1, 2);  // wrong digit (solution has 1)
  auto result = kakuro::fillSolution(gs);
  CHECK_MSG(result.ok, result.error);
  CHECK_MSG(kakuro::puzzleComplete(gs.board()), "grid should be complete after solve");
  CHECK(gs.revealed());
  CHECK(!gs.won());  // solving does not count as a win
  // The wrong digit is marked.
  CHECK_EQ(result.wrongCells.size(), 1u);
  if (result.wrongCells.size() == 1) {
    CHECK_EQ(result.wrongCells[0], gs.board().index(1, 1));
  }
  // One undo removes the whole fill.
  gs.undo();
  CHECK_EQ(gs.board().cell(2, 2).digit, 0);
  CHECK_EQ(gs.board().cell(1, 1).digit, 2);  // the player's own digit is back
}

void testStepSolve() {
  GameState gs = specGame();
  int steps = 0;
  bool solved = false;
  for (int i = 0; i < 10 && !solved; ++i) {
    auto step = kakuro::stepSolve(gs);
    CHECK_MSG(step.ok, step.error);
    if (!step.ok) return;
    CHECK(!step.explanation.empty());
    CHECK(step.digit >= 1 && step.digit <= 9);
    ++steps;
    solved = step.solved;
  }
  CHECK_EQ(steps, 4);
  CHECK(solved);
  CHECK_MSG(gs.won() == false, "step solve must not count as a win");
  // Every step is undoable.
  for (int i = 0; i < 4; ++i) gs.undo();
  CHECK_EQ(gs.board().cell(1, 1).digit, 0);
}

void testStepSolveOnMistake() {
  GameState gs = specGame();
  gs.setDigit(1, 1, 2);
  gs.setDigit(1, 2, 2);
  auto step = kakuro::stepSolve(gs);
  CHECK(!step.ok);
  CHECK_MSG(step.error.find("mistake") != std::string::npos, step.error);
}

void testStepSolveFallbackExplains() {
  // grid13 needs search: the step must say so honestly.
  GameState gs = GameState(grid13());
  auto step = kakuro::stepSolve(gs);
  CHECK_MSG(step.ok, step.error);
  CHECK(!step.fromLogic);
  CHECK_MSG(step.explanation.find("No simple rule") != std::string::npos,
            step.explanation);
}

void testAutoNotes() {
  GameState gs = specGame();
  auto result = kakuro::autoNotes(gs, false);
  CHECK_MSG(result.ok, result.error);
  CHECK(!result.wouldOverwrite);
  // Candidate masks: (1,1)={1}, (1,2)={1,2}, (2,1)={1,3}, (2,2)={1}.
  CHECK_EQ(gs.board().cell(1, 1).notes, static_cast<uint16_t>(1));
  CHECK_EQ(gs.board().cell(1, 2).notes, static_cast<uint16_t>(3));
  CHECK_EQ(gs.board().cell(2, 1).notes, static_cast<uint16_t>(5));
  CHECK_EQ(gs.board().cell(2, 2).notes, static_cast<uint16_t>(1));
  CHECK_EQ(result.filledCells.size(), 4u);
  // Undoable.
  gs.undo();
  CHECK_EQ(gs.board().cell(1, 1).notes, 0);
}

void testAutoNotesKeepsPlayerNotes() {
  GameState gs = specGame();
  gs.toggleNote(1, 1, 5);  // player's own note (5 is not even a candidate)
  auto result = kakuro::autoNotes(gs, false);
  CHECK(result.ok);
  CHECK(result.wouldOverwrite);
  CHECK_EQ(result.overwriteCells.size(), 1u);
  if (result.overwriteCells.size() == 1) {
    CHECK_EQ(result.overwriteCells[0], gs.board().index(1, 1));
  }
  // The player's note survived; other cells got notes.
  CHECK_EQ(gs.board().cell(1, 1).notes, static_cast<uint16_t>(16));
  CHECK_EQ(gs.board().cell(1, 2).notes, static_cast<uint16_t>(3));
  // With overwrite=true the player's note is replaced.
  auto result2 = kakuro::autoNotes(gs, true);
  CHECK(result2.ok);
  CHECK(!result2.wouldOverwrite);
  CHECK_EQ(gs.board().cell(1, 1).notes, static_cast<uint16_t>(1));
}

void testAutoNotesSkipsFilledCells() {
  GameState gs = specGame();
  gs.setDigit(1, 1, 1);
  auto result = kakuro::autoNotes(gs, false);
  CHECK(result.ok);
  CHECK_EQ(result.filledCells.size(), 3u);
  CHECK_EQ(gs.board().cell(1, 1).notes, 0);
}

void testAnalyzerRatesSpecPuzzleEasy() {
  std::string err;
  auto spec = kakuro::parsePuzzleText("# 4\\ 3\\\n\\3 . .\n\\4 . .\n", &err);
  CHECK(spec.has_value());
  if (!spec.has_value()) return;
  auto analysis = kakuro::analyzePuzzle(*spec);
  CHECK(analysis.difficulty == kakuro::DifficultyLevel::Easy);
  CHECK_EQ(analysis.logicSteps, 4);
  CHECK_EQ(analysis.maxTechnique, 1);
  CHECK(!analysis.needsSearch);
}

void testAnalyzerRatesSearchPuzzleHard() {
  auto analysis = kakuro::analyzePuzzle(grid13());
  CHECK(analysis.needsSearch);
  CHECK(analysis.difficulty == kakuro::DifficultyLevel::Hard);
}

void testDifficultyNames() {
  CHECK_EQ(std::string(kakuro::difficultyName(kakuro::DifficultyLevel::Easy)),
           std::string("easy"));
  CHECK_EQ(std::string(kakuro::difficultyName(kakuro::DifficultyLevel::Medium)),
           std::string("medium"));
  CHECK_EQ(std::string(kakuro::difficultyName(kakuro::DifficultyLevel::Hard)),
           std::string("hard"));
}

}  // namespace

int main() {
  tf::currentSuite() = "helpers tests";
  RUN_TEST(testHintLevel1PointsWithoutSpoiling);
  RUN_TEST(testHintLevel2Explains);
  RUN_TEST(testHintLevel3FillsUndoably);
  RUN_TEST(testHintOnMistakenBoard);
  RUN_TEST(testHintOnUnsolvablePosition);
  RUN_TEST(testHintWhenEngineStuck);
  RUN_TEST(testCheckSolvable);
  RUN_TEST(testCheckDeadEndVisible);
  RUN_TEST(testCheckDeadEndSilent);
  RUN_TEST(testCheckUncertain);
  RUN_TEST(testCheckIgnoresNotes);
  RUN_TEST(testFillSolution);
  RUN_TEST(testStepSolve);
  RUN_TEST(testStepSolveOnMistake);
  RUN_TEST(testStepSolveFallbackExplains);
  RUN_TEST(testAutoNotes);
  RUN_TEST(testAutoNotesKeepsPlayerNotes);
  RUN_TEST(testAutoNotesSkipsFilledCells);
  RUN_TEST(testAnalyzerRatesSpecPuzzleEasy);
  RUN_TEST(testAnalyzerRatesSearchPuzzleHard);
  RUN_TEST(testDifficultyNames);
  return tf::summary();
}