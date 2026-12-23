#pragma once
// Parses and validates Kakuro puzzle text files.
// Format: one row per line, cells separated by spaces.
//   '#'            black cell without clue
//   '.'            white cell
//   'D\A'          clue cell: down sum D, across sum A (either side may be empty)
// Lines starting with ';' are comments; blank lines are ignored.

#include <optional>
#include <string>

#include "core/board.h"

namespace kakuro {

// Parses puzzle text into a Board. On failure returns nullopt and sets *error
// to a human-readable message. Never throws.
std::optional<Board> parsePuzzleText(const std::string& text, std::string* error);

// Reads a file and parses it. On failure returns nullopt and sets *error.
std::optional<Board> parsePuzzleFile(const std::string& path, std::string* error);

}  // namespace kakuro