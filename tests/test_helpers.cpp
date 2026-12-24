// Tests for hints, position check, solve, step-by-step solve, auto notes
// and the difficulty analyzer.
#include <algorithm>
#include <fstream>
#include <string>

#include "core/analyzer.h"
#include "core/helpers.h"
#include "core/parser.h"
#include "core/rules.h"
#include "core/solver.h"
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

// A bundled easy puzzle plus its unique solution, for the blame tests:
// they need a board big enough to hold wrong digits among correct ones.
struct RefPuzzle {
  Board puzzle;
  Board sol;              // the unique solution
  std::vector<int> whites;  // white cell indices, scan order
};

std::string readWholeFile(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(in)),
                     std::istreambuf_iterator<char>());
}

RefPuzzle loadRefPuzzle(const char* name) {
  RefPuzzle ref;
  std::string err;
  auto parsed = kakuro::parsePuzzleText(
      readWholeFile(std::string(KAKURO_PUZZLES_DIR) + "/easy/" + name +
                    ".kakuro"),
      &err);
  if (!parsed) {
    std::cerr << name << ".kakuro parse failed: " << err << "\n";
    return ref;
  }
  ref.puzzle = *parsed;
  auto outcome = kakuro::solveBoard(ref.puzzle, 1000000);
  if (outcome.result != kakuro::SolveResult::Unique || !outcome.solution) {
    std::cerr << name << ".kakuro is not unique\n";
    return ref;
  }
  ref.sol = *outcome.solution;
  for (int idx = 0; idx < static_cast<int>(ref.sol.cells().size()); ++idx) {
    if (ref.sol.cells()[static_cast<size_t>(idx)].kind == kakuro::CellKind::White) {
      ref.whites.push_back(idx);
    }
  }
  return ref;
}

// The cells of the across and down runs through idx, as a set-friendly
// sorted vector. Used as the expected level-2 area.
std::vector<int> runsThrough(const Board& board, int idx) {
  std::vector<int> out;
  int r = board.rowOf(idx);
  int c = board.colOf(idx);
  const int runIdx[2] = {board.acrossRunOf(r, c), board.downRunOf(r, c)};
  for (int ri : runIdx) {
    if (ri < 0) continue;
    for (int cellIdx : board.runs()[static_cast<size_t>(ri)].cells) {
      out.push_back(cellIdx);
    }
  }
  std::sort(out.begin(), out.end());
  out.erase(std::unique(out.begin(), out.end()), out.end());
  return out;
}

// Copies the solution, puts `digit` at wrongIdx and blanks one companion
// cell in each of its runs, so no completed run is wrong. Returns false
// when that placement does not create a silent dead end (a visible rule
// fires, or the position could still be completed).
bool silentDeadEnd(const Board& sol, int wrongIdx, int digit, Board* out) {
  *out = sol;
  int r = out->rowOf(wrongIdx);
  int c = out->colOf(wrongIdx);
  std::vector<int> blanks;
  for (int ri : {out->acrossRunOf(r, c), out->downRunOf(r, c)}) {
    if (ri < 0) return false;
    int blank = -1;
    for (int idx : out->runs()[static_cast<size_t>(ri)].cells) {
      if (idx != wrongIdx) {
        blank = idx;
        break;
      }
    }
    if (blank < 0) return false;
    blanks.push_back(blank);
  }
  for (int blank : blanks) {
    out->cell(out->rowOf(blank), out->colOf(blank)).digit = 0;
  }
  out->cell(r, c).digit = digit;
  for (const kakuro::Run& run : out->runs()) {
    if (kakuro::runStatusIsBad(kakuro::runStatus(*out, run))) return false;
  }
  auto s = kakuro::solveBoard(*out, 200000);
  return s.result == kakuro::SolveResult::None;
}

// Builds a GameState from a board of digits on top of the ref puzzle.
GameState gameStateWith(const RefPuzzle& ref, const Board& digits) {
  GameState gs(ref.puzzle);
  for (int idx = 0; idx < static_cast<int>(digits.cells().size()); ++idx) {
    int d = digits.cells()[static_cast<size_t>(idx)].digit;
    if (d > 0) {
      gs.setDigit(digits.rowOf(idx), digits.colOf(idx), d);
    }
  }
  return gs;
}

// Finds a wrong digit at wrongIdx that makes a silent dead end; returns
// false when none of 1..9 does.
bool findSilentDeadEnd(const RefPuzzle& ref, int wrongIdx, Board* out,
                       int* digitOut) {
  for (int d = 1; d <= 9; ++d) {
    if (d == ref.sol.cells()[static_cast<size_t>(wrongIdx)].digit) continue;
    if (silentDeadEnd(ref.sol, wrongIdx, d, out)) {
      *digitOut = d;
      return true;
    }
  }
  return false;
}

Board grid13() {
  std::string err;
  auto board = kakuro::parsePuzzleText("# # # #\n# 13\\ 10\\ #\n\\11 . . #\n\\12 . . #\n", &err);
  if (!board) std::cerr << "parse failed: " << err << "\n";
  return board.value_or(Board{});
}

Board wideGrid() {
  // 2x2 white block whose four runs all sum to 7: no technique of the
  // logic engine makes any progress here, yet the grid is solvable.
  std::string err;
  auto board =
      kakuro::parsePuzzleText("# # #\n# 7\\ 7\\\n\\7 . .\n\\7 . .\n", &err);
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
  // The all-7 grid: no technique applies at all, so the hint has to say
  // so honestly instead of pretending to know something.
  GameState gs = GameState(wideGrid());
  auto hint = kakuro::giveHint(gs, 1);
  CHECK_MSG(hint.ok, hint.message);
  CHECK_MSG(hint.message.find("No simple rule") != std::string::npos,
            hint.message);
  CHECK(!hint.cells.empty());
  auto hint2 = kakuro::giveHint(gs, 2);
  CHECK_MSG(hint2.message.find("No simple technique remains") !=
                std::string::npos,
            hint2.message);
  // Level 3 fills a digit from a solution.
  auto hint3 = kakuro::giveHint(gs, 3);
  CHECK_MSG(hint3.ok, hint3.message);
  CHECK(hint3.fillDigit >= 1 && hint3.fillDigit <= 9);
}

void testHintSharesChainWithoutForcedDigit() {
  // The 13/10/11/12 grid has several solutions, so no digit can be
  // forced there — but the engine does rule digits out (run
  // arrangement), and a level-2 hint must share that finding instead of
  // claiming nothing applies.
  GameState gs = GameState(grid13());
  auto hint1 = kakuro::giveHint(gs, 1);
  CHECK_MSG(hint1.ok, hint1.message);
  CHECK_MSG(hint1.message.find("ruled out") != std::string::npos,
            hint1.message);
  auto hint = kakuro::giveHint(gs, 2);
  CHECK_MSG(hint.ok, hint.message);
  CHECK_MSG(hint.message.find("ways of adding up") != std::string::npos,
            hint.message);
  CHECK_MSG(hint.message.find("forces a digit yet") != std::string::npos,
            hint.message);
  CHECK_MSG(hint.message.find("No simple technique remains") ==
                std::string::npos,
            hint.message);
}

void testHintOnSolvedBoard() {
  // Finishing the puzzle and asking for a hint must not read as "this
  // puzzle is stuck".
  GameState gs = specGame();
  for (int i = 0; i < 10 && !kakuro::puzzleComplete(gs.board()); ++i) {
    auto hint = kakuro::giveHint(gs, 3);
    CHECK_MSG(hint.ok, hint.message);
  }
  CHECK(kakuro::puzzleComplete(gs.board()));
  for (int level = 1; level <= 3; ++level) {
    auto hint = kakuro::giveHint(gs, level);
    CHECK_MSG(hint.ok, hint.message);
    CHECK_MSG(hint.message.find("already solved") != std::string::npos,
              hint.message);
  }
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

// One wrong digit among correct ones, placed before / between / after
// them: level 3 must name exactly the wrong cell and never a correct one;
// level 2 must point at the runs around it, not at every entered cell.
void testCheckBlamesOnlyWrongDigit() {
  // Use the first bundled easy puzzle where all three placements (first,
  // middle, last white cell) admit a silent dead end.
  RefPuzzle ref;
  int wrongIdx[3] = {-1, -1, -1};
  Board outs[3];
  for (const char* name : {"welcome", "garden", "meadow", "stroll",
                           "sunrise"}) {
    ref = loadRefPuzzle(name);
    const int n = static_cast<int>(ref.whites.size());
    if (n < 8) continue;
    const int ranks[3] = {0, n / 2, n - 1};
    bool all = true;
    for (int w = 0; w < 3; ++w) {
      int digit = 0;
      if (!findSilentDeadEnd(ref, ref.whites[static_cast<size_t>(ranks[w])],
                             &outs[w], &digit)) {
        all = false;
        break;
      }
      wrongIdx[w] = ref.whites[static_cast<size_t>(ranks[w])];
    }
    if (all) break;
  }
  CHECK_MSG(wrongIdx[0] >= 0 && wrongIdx[1] >= 0 && wrongIdx[2] >= 0,
            "no bundled easy puzzle offers all three placements");
  if (wrongIdx[0] < 0) return;
  for (int w = 0; w < 3; ++w) {
    GameState gs = gameStateWith(ref, outs[w]);
    // The wrong digit really sits before / between / after the correct
    // ones in scan order.
    int before = 0, after = 0;
    for (int idx : ref.whites) {
      if (idx == wrongIdx[w]) continue;
      if (idx < wrongIdx[w]) ++before; else ++after;
    }
    if (w == 0) CHECK_EQ(before, 0);
    if (w == 1) CHECK(before > 0 && after > 0);
    if (w == 2) CHECK_EQ(after, 0);

    auto r3 = kakuro::checkPosition(gs, 3);
    CHECK_MSG(r3.verdict == PositionVerdict::DeadEnd, r3.message);
    CHECK_EQ(r3.wrongCells.size(), 1u);
    if (r3.wrongCells.size() == 1) {
      CHECK_EQ(r3.wrongCells[0], wrongIdx[w]);
    }
    auto r2 = kakuro::checkPosition(gs, 2);
    CHECK_MSG(r2.verdict == PositionVerdict::DeadEnd, r2.message);
    std::vector<int> expected = runsThrough(ref.puzzle, wrongIdx[w]);
    std::vector<int> area = r2.areaCells;
    std::sort(area.begin(), area.end());
    CHECK_MSG(area == expected,
              "level 2 area is not the runs around the wrong cell");
    auto r1 = kakuro::checkPosition(gs, 1);
    CHECK(r1.verdict == PositionVerdict::DeadEnd);
    CHECK(r1.wrongCells.empty());
  }
}

// Two wrong digits: both are named, and the area covers their runs.
// Wrong digits a and b at i1 and i2 (one companion cell of each run
// blanked, so no completed run is wrong): does that leave a silent dead
// end? Fills out/d1/d2 when yes.
bool tryTwoWrong(const RefPuzzle& ref, int i1, int i2, int a, int b,
                 Board* out, int* d1, int* d2) {
  Board probe = ref.sol;
  int r1 = probe.rowOf(i1), c1 = probe.colOf(i1);
  int r2 = probe.rowOf(i2), c2 = probe.colOf(i2);
  probe.cell(r1, c1).digit = a;
  probe.cell(r2, c2).digit = b;
  std::vector<int> blanks;
  for (int wi : {i1, i2}) {
    int r = probe.rowOf(wi), c = probe.colOf(wi);
    for (int ri : {probe.acrossRunOf(r, c), probe.downRunOf(r, c)}) {
      if (ri < 0) return false;
      int blank = -1;
      for (int idx : probe.runs()[static_cast<size_t>(ri)].cells) {
        if (idx != i1 && idx != i2) {
          blank = idx;
          break;
        }
      }
      if (blank < 0) return false;
      blanks.push_back(blank);
    }
  }
  std::sort(blanks.begin(), blanks.end());
  blanks.erase(std::unique(blanks.begin(), blanks.end()), blanks.end());
  for (int blank : blanks) {
    probe.cell(probe.rowOf(blank), probe.colOf(blank)).digit = 0;
  }
  for (const kakuro::Run& run : probe.runs()) {
    if (kakuro::runStatusIsBad(kakuro::runStatus(probe, run))) return false;
  }
  auto s = kakuro::solveBoard(probe, 200000);
  if (s.result != kakuro::SolveResult::None) return false;
  *out = probe;
  *d1 = a;
  *d2 = b;
  return true;
}

void testCheckBlamesTwoWrongDigits() {
  // Same selection: the first bundled easy puzzle big enough for two
  // wrong digits that still leave a silent dead end.
  RefPuzzle ref;
  Board out;
  int d1 = 0, d2 = 0;
  int i1 = -1, i2 = -1;
  bool built = false;
  for (const char* name : {"welcome", "garden", "meadow", "stroll",
                           "sunrise"}) {
    ref = loadRefPuzzle(name);
    const int n = static_cast<int>(ref.whites.size());
    if (n < 10) continue;
    i1 = ref.whites[1];
    i2 = ref.whites[n - 2];
    built = false;
    for (int a = 1; a <= 9 && !built; ++a) {
      if (a == ref.sol.cells()[static_cast<size_t>(i1)].digit) continue;
      for (int b = 1; b <= 9 && !built; ++b) {
        if (b == ref.sol.cells()[static_cast<size_t>(i2)].digit) continue;
        built = tryTwoWrong(ref, i1, i2, a, b, &out, &d1, &d2);
      }
    }
    if (built) break;
  }
  CHECK_MSG(built, "no two-wrong silent dead end on the bundled easy puzzles");
  if (!built) return;
  GameState gs = gameStateWith(ref, out);
  auto r3 = kakuro::checkPosition(gs, 3);
  CHECK_MSG(r3.verdict == PositionVerdict::DeadEnd, r3.message);
  std::vector<int> expect = {i1, i2};
  std::sort(expect.begin(), expect.end());
  std::vector<int> got = r3.wrongCells;
  std::sort(got.begin(), got.end());
  CHECK_MSG(got == expect, "wrong cells named were not exactly the two wrong");
  auto r2 = kakuro::checkPosition(gs, 2);
  std::vector<int> expected;
  for (int wi : {i1, i2}) {
    for (int cellIdx : runsThrough(ref.puzzle, wi)) {
      expected.push_back(cellIdx);
    }
  }
  std::sort(expected.begin(), expected.end());
  expected.erase(std::unique(expected.begin(), expected.end()), expected.end());
  std::vector<int> area = r2.areaCells;
  std::sort(area.begin(), area.end());
  CHECK_MSG(area == expected, "level 2 area is not the runs of both");
  CHECK(d1 > 0 && d2 > 0);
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
  RUN_TEST(testHintSharesChainWithoutForcedDigit);
  RUN_TEST(testHintOnSolvedBoard);
  RUN_TEST(testCheckSolvable);
  RUN_TEST(testCheckDeadEndVisible);
  RUN_TEST(testCheckDeadEndSilent);
  RUN_TEST(testCheckBlamesOnlyWrongDigit);
  RUN_TEST(testCheckBlamesTwoWrongDigits);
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