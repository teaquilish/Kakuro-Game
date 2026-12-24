#include "core/helpers.h"

#include <algorithm>
#include <cstdint>
#include <sstream>

#include "core/combinations.h"
#include "core/logic.h"
#include "core/rules.h"
#include "core/solver.h"

namespace kakuro {
namespace {

std::string cellName(const Board& board, int idx) {
  return kakuroCellName(board, idx);
}

// Clue-relative description of idx inside the run `runIndex`: the first
// cell of the run is named by the direction its clue leads (across runs
// go right of the clue, down runs below it); later cells count their
// position from the clue ("2nd", "3rd", ...). Used when a message is
// about one run.
std::string cellNameInRun(const Board& board, int runIndex, int idx) {
  const Run& run = board.runs()[static_cast<size_t>(runIndex)];
  for (size_t i = 0; i < run.cells.size(); ++i) {
    if (run.cells[i] != idx) continue;
    if (i == 0) {
      return "the cell " + std::string(run.horizontal ? "right of" : "below") +
             " the " + std::to_string(run.sum);
    }
    int pos = static_cast<int>(i) + 1;
    std::string ord = (pos == 2)   ? "2nd"
                      : (pos == 3) ? "3rd"
                                   : std::to_string(pos) + "th";
    return "the " + ord + " cell of the " + kakuroRunName(board, run);
  }
  return "this cell";  // callers only pass cells of the run
}

// All cells of a run, as a vector.
std::vector<int> runCells(const Board& board, int runIndex) {
  return board.runs()[static_cast<size_t>(runIndex)].cells;
}

// The run with the fewest still-valid combinations (the most constrained
// area), used when the engine is stuck but the position is solvable.
int mostConstrainedRun(const Board& board) {
  int best = -1;
  size_t bestCount = SIZE_MAX;
  for (int ri = 0; ri < static_cast<int>(board.runs().size()); ++ri) {
    const Run& run = board.runs()[static_cast<size_t>(ri)];
    uint16_t used = 0;
    for (int idx : run.cells) {
      int d = board.cells()[static_cast<size_t>(idx)].digit;
      if (d > 0) used = static_cast<uint16_t>(used | (1u << (d - 1)));
    }
    size_t count = 0;
    for (uint16_t m : combinationsFor(run.sum, static_cast<int>(run.cells.size()))) {
      if ((m & used) == used) ++count;
    }
    if (count < bestCount) {
      bestCount = count;
      best = ri;
    }
  }
  return best;
}

// Entered digits that differ from the solution (0 counts as "not wrong").
std::vector<int> wrongDigitsVs(const Board& board, const Board& solution) {
  std::vector<int> wrong;
  for (int idx = 0; idx < static_cast<int>(board.cells().size()); ++idx) {
    const Cell& c = board.cells()[static_cast<size_t>(idx)];
    if (c.kind != CellKind::White || c.digit == 0) continue;
    int solDigit =
        solution.cells()[static_cast<size_t>(idx)].digit;
    if (solDigit != 0 && c.digit != solDigit) wrong.push_back(idx);
  }
  return wrong;
}

}  // namespace

HintResult giveHint(GameState& gs, int level) {
  HintResult result;
  if (level < 1 || level > 3) {
    result.message = "Hint level must be 1, 2 or 3.";
    return result;
  }
  const Board& board = gs.board();

  // 0) A finished board has nothing to hint about; saying "no technique
  // applies" here would read as "this puzzle is stuck".
  if (puzzleComplete(board)) {
    result.ok = true;
    result.message = "This puzzle is already solved.";
    return result;
  }

  // 1) A mistake on the board: say so instead of hinting on top of it.
  LogicEngine engine(board);
  std::string why;
  if (engine.broken(&why)) {
    result.message = "There is a mistake on the board: " + why +
                     " Fix it first (Check position can help).";
    return result;
  }

  // 2) Entered digits that cannot be completed: say so as well.
  auto posCheck = solveBoard(board, 200000);
  if (posCheck.result == SolveResult::None) {
    result.message =
        "The digits you entered cannot lead to a solution. Use Check "
        "position to find the wrong cells.";
    return result;
  }

  // 3) Ask the logic engine.
  auto analysis = analyzeNext(board);
  if (!analysis.problem.empty()) {
    result.message = "There is a mistake on the board: " + analysis.problem;
    return result;
  }

  if (analysis.forced.has_value()) {
    const LogicStep& step = *analysis.forced;
    if (level == 1) {
      result.ok = true;
      // Point at the whole run, not just the cell.
      result.cells = runCells(board, step.runIndex);
      std::ostringstream msg;
      msg << "Look at the highlighted cells around "
          << cellNameInRun(board, step.runIndex, step.cell) << ".";
      result.message = msg.str();
      return result;
    }
    if (level == 2) {
      result.ok = true;
      result.cells = step.cells;
      std::ostringstream msg;
      for (const LogicStep& chainStep : analysis.chain) {
        msg << chainStep.reason << " ";
      }
      msg << step.reason;
      result.message = msg.str();
      return result;
    }
    // Level 3: fill the digit as an undoable move.
    int r = board.rowOf(step.cell);
    int c = board.colOf(step.cell);
    if (!gs.setDigit(r, c, step.digit, true)) {
      result.message = "Could not fill the digit (the cell changed?).";
      return result;
    }
    result.ok = true;
    result.cells = step.cells;
    result.fillCell = step.cell;
    result.fillDigit = step.digit;
    std::ostringstream msg;
    msg << step.reason << " I filled it in.";
    result.message = msg.str();
    return result;
  }

  // 4) No forced digit right now. The engine may still have ruled
  // digits out along the way; share what it found before falling back.
  result.cells = runCells(board, mostConstrainedRun(board));
  if (level == 1) {
    result.ok = true;
    std::ostringstream msg;
    if (!analysis.chain.empty()) {
      msg << "A few digits are ruled out, but nothing is forced yet. Look "
             "at the highlighted cells: they have the fewest options left.";
    } else {
      msg << "No simple rule applies right now. Look at the highlighted "
             "cells: they have the fewest options left.";
    }
    result.message = msg.str();
    return result;
  }
  if (level == 2) {
    result.ok = true;
    std::ostringstream msg;
    for (const LogicStep& chainStep : analysis.chain) {
      msg << chainStep.reason << " ";
    }
    if (!analysis.chain.empty()) {
      msg << "None of this forces a digit yet. The highlighted cells have "
             "the fewest options left.";
    } else {
      msg << "No simple technique remains for this position; it needs "
             "trial and deeper reasoning. The highlighted cells have the "
             "fewest options.";
    }
    result.message = msg.str();
    return result;
  }
  // Level 3: fill a digit from the solution.
  if (posCheck.result == SolveResult::Limit || !posCheck.solution.has_value()) {
    result.message = "Could not work out the next digit in time.";
    return result;
  }
  const Board& solution = *posCheck.solution;
  int target = -1;
  for (int idx = 0; idx < static_cast<int>(board.cells().size()); ++idx) {
    const Cell& c = board.cells()[static_cast<size_t>(idx)];
    if (c.kind == CellKind::White && c.digit == 0 &&
        solution.cells()[static_cast<size_t>(idx)].digit != 0) {
      target = idx;
      break;
    }
  }
  if (target < 0) {
    result.message = "The grid is already full.";
    return result;
  }
  int digit = solution.cells()[static_cast<size_t>(target)].digit;
  if (!gs.setDigit(board.rowOf(target), board.colOf(target), digit, true)) {
    result.message = "Could not fill the digit.";
    return result;
  }
  result.ok = true;
  result.fillCell = target;
  result.fillDigit = digit;
  std::ostringstream msg;
  msg << "No simple rule forces a digit here, so the solution needs " << digit
      << " at " << cellName(board, target)
      << " (deeper reasoning). I filled it in.";
  result.message = msg.str();
  return result;
}

PositionCheckResult checkPosition(const GameState& gs, int level,
                                  long long nodeLimit) {
  PositionCheckResult result;
  const Board& board = gs.board();

  // Visible rule violations are an immediate dead end.
  for (int ri = 0; ri < static_cast<int>(board.runs().size()); ++ri) {
    const Run& run = board.runs()[static_cast<size_t>(ri)];
    RunStatus s = runStatus(board, run);
    if (!runStatusIsBad(s)) continue;
    result.verdict = PositionVerdict::DeadEnd;
    std::ostringstream msg;
    msg << "Dead end: ";
    switch (s) {
      case RunStatus::Duplicate:
        msg << "the " << kakuroRunName(board, run)
            << " has the same digit twice.";
        break;
      case RunStatus::SumTooLarge:
        msg << "the digits in the " << kakuroRunName(board, run)
            << " already add up to more than " << run.sum << ".";
        break;
      default:
        msg << "the " << kakuroRunName(board, run)
            << " is full but its digits do not add up to " << run.sum << ".";
        break;
    }
    result.message = msg.str();
    if (level >= 2) result.areaCells = runCells(board, ri);
    if (level >= 3) result.wrongCells = runCells(board, ri);
    return result;
  }

  auto outcome = solveBoard(board, nodeLimit);
  switch (outcome.result) {
    case SolveResult::Unique:
    case SolveResult::Multiple:
      result.verdict = PositionVerdict::Solvable;
      result.message =
          outcome.result == SolveResult::Unique
              ? "Good news: everything you entered still fits, and there "
                "is exactly one way to finish."
              : "Good news: everything you entered still fits, and there "
                "is more than one way to finish.";
      return result;
    case SolveResult::Limit:
      result.verdict = PositionVerdict::Uncertain;
      result.message = "Could not tell in time.";
      return result;
    case SolveResult::None:
      break;  // dead end, handled below
  }

  // Dead end without a visible violation. Every puzzle we bundle or
  // generate has exactly one solution, so the honest answer is a
  // comparison: the entered digits that differ from it. The old search
  // (blank one digit, keep it blanked, re-solve) blamed every correct
  // digit after the first wrong one, because once the probe was solvable
  // it stayed solvable. A puzzle with several solutions has no such
  // truth; there we keep a search but stop as soon as the board can be
  // completed again.
  result.verdict = PositionVerdict::DeadEnd;
  result.message = "With the digits you entered this puzzle cannot be "
                   "finished. Check position can point at the wrong cells.";
  std::vector<int> entered;
  for (int idx = 0; idx < static_cast<int>(board.cells().size()); ++idx) {
    const Cell& c = board.cells()[static_cast<size_t>(idx)];
    if (c.kind == CellKind::White && c.digit != 0) entered.push_back(idx);
  }
  std::vector<int> wrong;
  auto orig = solveBoard(gs.puzzle(), nodeLimit);
  if (orig.result == SolveResult::Unique && orig.solution.has_value()) {
    wrong = wrongDigitsVs(board, *orig.solution);
  } else {
    Board probe = board;
    for (int idx : entered) {
      int r = probe.rowOf(idx);
      int c = probe.colOf(idx);
      probe.cell(r, c).digit = 0;
      auto retry = solveBoard(probe, 100000);
      if (retry.result != SolveResult::None) {
        wrong.push_back(idx);  // without this digit the board completes
        break;                 // later entered digits are not the cause
      }
      probe.cell(r, c).digit = board.cells()[static_cast<size_t>(idx)].digit;
    }
  }
  if (wrong.empty()) {
    result.message +=
        " No single digit is clearly wrong; the mistake involves several "
        "cells in the highlighted area.";
    if (level >= 2) result.areaCells = entered;
    return result;
  }
  // Level 2 points at a small area — the runs that hold the wrong
  // digits — without naming the cells; level 3 names them.
  if (level >= 2) {
    std::vector<bool> seenCell(board.cells().size(), false);
    for (int idx : wrong) {
      int r = board.rowOf(idx);
      int c = board.colOf(idx);
      const int runIdx[2] = {board.acrossRunOf(r, c), board.downRunOf(r, c)};
      for (int ri : runIdx) {
        if (ri < 0) continue;
        for (int cellIdx : runCells(board, ri)) {
          if (!seenCell[static_cast<size_t>(cellIdx)]) {
            seenCell[static_cast<size_t>(cellIdx)] = true;
            result.areaCells.push_back(cellIdx);
          }
        }
      }
    }
  }
  if (level >= 3) {
    result.wrongCells = wrong;
    result.message += " These cells hold the wrong digits:";
    for (int idx : wrong) result.message += " " + cellName(board, idx);
    result.message += ".";
  } else if (level == 2) {
    result.message += " The highlighted cells hold the problem.";
  }
  return result;
}

FillSolutionResult fillSolution(GameState& gs) {
  FillSolutionResult result;
  auto outcome = solveBoard(gs.puzzle(), 1000000);
  if (outcome.result != SolveResult::Unique || !outcome.solution.has_value()) {
    result.error = "This puzzle does not have exactly one solution, so it "
                   "cannot be filled automatically.";
    return result;
  }
  const Board& solution = *outcome.solution;
  result.wrongCells = wrongDigitsVs(gs.board(), solution);

  std::vector<CellChange> changes;
  for (int idx = 0; idx < static_cast<int>(gs.board().cells().size()); ++idx) {
    const Cell& c = gs.board().cells()[static_cast<size_t>(idx)];
    if (c.kind != CellKind::White) continue;
    int solDigit = solution.cells()[static_cast<size_t>(idx)].digit;
    if (c.digit == solDigit && c.notes == 0) continue;
    CellChange ch;
    ch.cell = idx;
    ch.oldDigit = c.digit;
    ch.newDigit = solDigit;
    ch.oldNotes = c.notes;
    ch.newNotes = 0;
    ch.oldHelper = gs.helperFlags()[static_cast<size_t>(idx)];
    ch.newHelper = 1;  // the solve button fills for the player
    changes.push_back(ch);
  }
  if (!changes.empty() && !gs.applyChanges(changes)) {
    result.error = "Could not apply the solution.";
    return result;
  }
  gs.setRevealed(true);
  std::ostringstream msg;
  msg << "I filled in the solution.";
  if (!result.wrongCells.empty()) {
    msg << " " << result.wrongCells.size() << " of your digits were wrong.";
  } else {
    msg << " None of your digits were wrong.";
  }
  msg << " Solving does not count as a win; undo is available.";
  result.message = msg.str();
  result.ok = true;
  return result;
}

StepSolveResult stepSolve(GameState& gs) {
  StepSolveResult result;
  if (puzzleComplete(gs.board())) {
    result.ok = true;
    result.explanation = "The puzzle is already complete.";
    result.solved = true;
    return result;
  }

  LogicEngine engine(gs.board());
  std::string why;
  if (engine.broken(&why)) {
    result.error = "Fix the mistake first: " + why;
    return result;
  }

  auto analysis = analyzeNext(gs.board());
  if (!analysis.problem.empty()) {
    result.error = "Fix the mistake first: " + analysis.problem;
    return result;
  }

  const LogicStep* step = nullptr;
  if (analysis.forced.has_value()) {
    step = &*analysis.forced;
  } else {
    // No simple technique: fall back to the solver and explain honestly.
    auto outcome = solveBoard(gs.board(), 300000);
    if (outcome.result == SolveResult::None) {
      result.error =
          "The current digits cannot be completed. Use Check position.";
      return result;
    }
    if (!outcome.solution.has_value()) {
      result.error = "Could not find the next move in time.";
      return result;
    }
    const Board& solution = *outcome.solution;
    int target = -1;
    for (int idx = 0; idx < static_cast<int>(gs.board().cells().size()); ++idx) {
      const Cell& c = gs.board().cells()[static_cast<size_t>(idx)];
      if (c.kind == CellKind::White && c.digit == 0 &&
          solution.cells()[static_cast<size_t>(idx)].digit != 0) {
        target = idx;
        break;
      }
    }
    if (target < 0) {
      result.error = "The grid is already full.";
      return result;
    }
    int digit = solution.cells()[static_cast<size_t>(target)].digit;
    if (!gs.setDigit(gs.board().rowOf(target), gs.board().colOf(target), digit,
                     true)) {
      result.error = "Could not apply the move.";
      return result;
    }
    result.ok = true;
    result.fromLogic = false;
    result.cell = target;
    result.digit = digit;
    std::ostringstream msg;
    msg << "No simple rule forces a digit here. The solution needs " << digit
        << " at " << cellName(gs.board(), target) << ".";
    if (!analysis.chain.empty()) msg << " (" << analysis.chain.back().reason << ")";
    result.explanation = msg.str();
    result.solved = puzzleComplete(gs.board());
    if (result.solved) gs.setRevealed(true);
    return result;
  }

  // Logic-forced move.
  int r = gs.board().rowOf(step->cell);
  int c = gs.board().colOf(step->cell);
  if (!gs.setDigit(r, c, step->digit, true)) {
    result.error = "Could not apply the move.";
    return result;
  }
  result.ok = true;
  result.cell = step->cell;
  result.digit = step->digit;
  std::ostringstream msg;
  for (const LogicStep& chainStep : analysis.chain) msg << chainStep.reason << " ";
  msg << step->reason;
  result.explanation = msg.str();
  result.solved = puzzleComplete(gs.board());
  if (result.solved) gs.setRevealed(true);
  return result;
}

AutoNotesResult autoNotes(GameState& gs, bool overwrite) {
  AutoNotesResult result;
  const Board& board = gs.board();
  auto cand = baseCandidates(board);
  std::vector<CellChange> changes;
  for (int idx = 0; idx < static_cast<int>(board.cells().size()); ++idx) {
    const Cell& c = board.cells()[static_cast<size_t>(idx)];
    if (c.kind != CellKind::White || c.digit != 0) continue;
    uint16_t want = cand[static_cast<size_t>(idx)];
    if (c.notes == want) continue;
    if (c.notes != 0 && !overwrite) {
      // The player's own notes: keep them and report that asking is needed.
      result.wouldOverwrite = true;
      result.overwriteCells.push_back(idx);
      continue;
    }
    CellChange ch;
    ch.cell = idx;
    ch.oldNotes = c.notes;
    ch.newNotes = want;
    changes.push_back(ch);
    result.filledCells.push_back(idx);
  }
  if (!changes.empty() && !gs.applyChanges(changes)) {
    result.error = "Could not apply the notes.";
    return result;
  }
  result.ok = true;
  return result;
}

}  // namespace kakuro