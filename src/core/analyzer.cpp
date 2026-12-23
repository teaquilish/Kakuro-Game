#include "core/analyzer.h"

#include "core/logic.h"
#include "core/rules.h"
#include "core/solver.h"

namespace kakuro {

PuzzleAnalysis analyzePuzzle(const Board& puzzle) {
  PuzzleAnalysis analysis;

  // Simulate a player who only uses the logic engine.
  Board board = puzzle;
  int steps = 0;
  int maxTechnique = 1;
  bool stuck = false;
  for (int round = 0; round < 1000; ++round) {
    auto result = analyzeNext(board);
    if (!result.problem.empty()) {
      // Should not happen for a valid puzzle without entered digits.
      stuck = true;
      break;
    }
    if (!result.forced.has_value()) {
      stuck = true;
      break;
    }
    const LogicStep& step = *result.forced;
    board.cell(board.rowOf(step.cell), board.colOf(step.cell)).digit = step.digit;
    ++steps;
    if (step.technique > maxTechnique) maxTechnique = step.technique;
  }
  analysis.logicSteps = steps;
  analysis.maxTechnique = maxTechnique;
  analysis.needsSearch = stuck && !puzzleComplete(board);

  // Informational: how much search a full solve takes.
  auto outcome = solveBoard(puzzle, 2000000);
  analysis.searchNodes = outcome.nodes;

  // Rating rules (tuned in phase 7 against generated puzzles; see DESIGN.md):
  //  - Hard: the logic engine gets stuck (trial/deeper reasoning needed),
  //    or the solution takes a very long chain of steps.
  //  - Medium: needs naked pairs/triples (technique 3) or a chain longer
  //    than 15 steps.
  //  - Easy: short chains of simple techniques only.
  if (analysis.needsSearch || steps > 60) {
    analysis.difficulty = DifficultyLevel::Hard;
  } else if (maxTechnique >= 3 || steps > 15) {
    analysis.difficulty = DifficultyLevel::Medium;
  } else {
    analysis.difficulty = DifficultyLevel::Easy;
  }
  return analysis;
}

const char* difficultyName(DifficultyLevel level) {
  switch (level) {
    case DifficultyLevel::Easy: return "easy";
    case DifficultyLevel::Medium: return "medium";
    case DifficultyLevel::Hard: return "hard";
  }
  return "unknown";
}

}  // namespace kakuro