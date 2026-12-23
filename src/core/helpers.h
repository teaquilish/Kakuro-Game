#pragma once
// Player helpers built on the logic engine and the solver:
// hints in three levels, position check, solve / step-by-step solve,
// and automatic notes. Everything that changes the board does so through
// game-state moves, so it stays undoable.

#include <string>
#include <vector>

#include "core/gamestate.h"

namespace kakuro {

// --- Hints ----------------------------------------------------------------
// Level 1: point at the area to look at.
// Level 2: explain the reasoning in plain language.
// Level 3: fill the digit in (as an undoable move).
struct HintResult {
  bool ok = false;        // false: no hint given (mistake, stuck, unknown)
  std::string message;    // always set: what the player should read
  std::vector<int> cells; // cells to highlight (area or explained cells)
  int fillCell = -1;      // level 3: cell that was filled
  int fillDigit = 0;
};

HintResult giveHint(GameState& gs, int level);

// --- Position check ---------------------------------------------------------
// Answers whether the entered digits (notes ignored) can still be solved.
enum class PositionVerdict { Solvable, DeadEnd, Uncertain };

struct PositionCheckResult {
  PositionVerdict verdict = PositionVerdict::Uncertain;
  std::string message;
  std::vector<int> areaCells;   // level >= 2 on a dead end: where to look
  std::vector<int> wrongCells;  // level >= 3 on a dead end: likely wrong cells
};

PositionCheckResult checkPosition(const GameState& gs, int level,
                                  long long nodeLimit = 300000);

// --- Solve ------------------------------------------------------------------
// Fills the grid with the original puzzle's solution as one undoable move.
// Does not count as a win; marks which entered digits were wrong.
struct FillSolutionResult {
  bool ok = false;
  std::string error;
  std::string message;
  std::vector<int> wrongCells;
};

FillSolutionResult fillSolution(GameState& gs);

// One step-by-step solve move: explains and applies the next digit.
struct StepSolveResult {
  bool ok = false;
  std::string error;
  std::string explanation;  // plain language for this move
  int cell = -1;
  int digit = 0;
  bool solved = false;      // the puzzle is complete after this step
  bool fromLogic = true;    // false: engine-assisted (search) move
};

StepSolveResult stepSolve(GameState& gs);

// --- Automatic notes ----------------------------------------------------------
// Fills the possible digits into empty cells. With overwrite=false the
// player's own notes are kept and wouldOverwrite reports that asking is
// needed before replacing them.
struct AutoNotesResult {
  bool ok = false;
  std::string error;
  std::vector<int> filledCells;
  bool wouldOverwrite = false;
  std::vector<int> overwriteCells;  // cells with the player's own notes
};

AutoNotesResult autoNotes(GameState& gs, bool overwrite);

}  // namespace kakuro