#pragma once
// Assist modes (item 6): what happens right after the player types a
// digit. Classic does nothing; Notes fills pencil notes for the empty
// cells of the runs that just got a digit; Lazy also fills the digits
// that are now forced by plain combination logic — never the hidden
// solution. Guesses with Keep/Discard (Try mode) live in GameState.
#include <cstdint>
#include <string>
#include <vector>

#include "core/board.h"

namespace kakuro {

enum class AssistMode : uint8_t { Classic = 0, Notes = 1, Lazy = 2 };

const char* assistModeName(AssistMode mode);
bool parseAssistMode(const std::string& name, AssistMode* out);

// A digit the combination logic forces on one cell (Lazy mode).
struct ForcedFill {
  int cell = -1;
  int digit = 0;
};

// A pencil-note mask for one empty cell (Notes mode).
struct NoteFill {
  int cell = -1;
  uint16_t mask = 0;
};

// Digits forced by the digit just entered at `cellIdx`: the empty cells
// of the runs through it are the only ones whose candidates changed; a
// cell is forced when exactly one digit can complete all of its runs
// (the "last empty cell of a run" case is the same rule: one cell left
// in a run leaves at most one candidate digit). Computed from the board
// as given: no chain reactions — the fills never look at each other —
// and the hidden solution is never consulted. A broken run (duplicate
// digit or an impossible sum) forces nothing.
std::vector<ForcedFill> forcedFillsAfter(const Board& board, int cellIdx);

// Pencil notes for the same affected cells: one mask per empty cell,
// the digits that could still go there (intersection of its runs, like
// the logic engine's candidates). Cells next to a broken run get none.
std::vector<NoteFill> notesAssistAfter(const Board& board, int cellIdx);

}  // namespace kakuro