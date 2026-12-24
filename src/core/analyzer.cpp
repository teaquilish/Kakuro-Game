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
    // The eliminations and arrangements that led to the forced digit
    // count as techniques the solve needed.
    for (const LogicStep& insight : result.chain) {
      int t = insight.technique;
      if (t >= 1 && t <= 5) ++analysis.techniqueSteps[t];
      if (t > maxTechnique) maxTechnique = t;
    }
    const LogicStep& step = *result.forced;
    board.cell(board.rowOf(step.cell), board.colOf(step.cell)).digit = step.digit;
    ++steps;
    int t = step.technique;
    if (t >= 1 && t <= 5) ++analysis.techniqueSteps[t];
    if (t > maxTechnique) maxTechnique = t;
  }
  analysis.logicSteps = steps;
  analysis.maxTechnique = maxTechnique;
  analysis.needsSearch = stuck && !puzzleComplete(board);

  // Informational: how much search a full solve takes.
  auto outcome = solveBoard(puzzle, 2000000);
  analysis.searchNodes = outcome.nodes;

  // Rating rules (item 4 of the review): difficulty follows the hardest
  // technique the solve needed and how often it was needed, not the step
  // count. Techniques 1-2 are everyday reasoning, 3 (naked pairs and
  // triples) is medium, 4 (run arrangement) and 5 (overlapping sum
  // comparison) are hard; a stuck engine still means hard, but accepted
  // puzzles never stick.
  int hardest = 1;
  for (int t = 1; t <= 5; ++t) {
    if (analysis.techniqueSteps[t] > 0) hardest = t;
  }
  int freq = analysis.techniqueSteps[hardest];
  if (analysis.needsSearch) {
    analysis.difficulty = DifficultyLevel::Hard;
  } else if (hardest >= 5 || (hardest == 4 && freq >= 3)) {
    analysis.difficulty = DifficultyLevel::Hard;
  } else if (hardest >= 3) {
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