#pragma once
// Difficulty rating by the techniques the logic engine needs, not just by
// grid size. Used by the generator to sort puzzles and by the menu to show
// what a bundled puzzle asks of the player.

#include "core/board.h"

namespace kakuro {

enum class DifficultyLevel { Easy, Medium, Hard };

struct PuzzleAnalysis {
  DifficultyLevel difficulty = DifficultyLevel::Hard;
  int logicSteps = 0;       // forced digits the logic engine needs
  int maxTechnique = 1;     // hardest technique index used (1..3)
  bool needsSearch = false; // the engine got stuck before solving
  long long searchNodes = 0;
};

// Simulates solving `puzzle` (no digits entered) with the logic engine and
// rates the result. Does not modify the puzzle.
PuzzleAnalysis analyzePuzzle(const Board& puzzle);

const char* difficultyName(DifficultyLevel level);

}  // namespace kakuro