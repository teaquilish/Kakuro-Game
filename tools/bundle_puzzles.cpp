// Creates the bundled puzzle library (SPEC phase 7): runs the generator
// with a fixed plan of (difficulty, name, size, seed) and writes
// <puzzles-dir>/<difficulty>/<name>.kakuro. The seeds make the result
// reproducible; existing files are kept unless --force is given. Every
// puzzle is written back through parse+solve to prove it parses and has
// exactly one solution before it is kept.
//
// Usage: bundle_puzzles <puzzles-dir> [--force]

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#include "core/board.h"
#include "core/generator.h"
#include "core/parser.h"
#include "core/solver.h"

namespace {

namespace fs = std::filesystem;
using kakuro::Board;
using kakuro::DifficultyLevel;
using kakuro::GenerateOptions;
using kakuro::GenerateOutcome;

struct Plan {
  const char* difficulty;
  const char* name;
  int size;
  unsigned int seed;
};

// Measured-good combinations (PROGRESS.md, item 4): with >= 50% white
// cells easy fits sizes 4..6, medium sizes 6..7 (size 8 is flaky) and
// hard sizes 7..9 (9x9 takes about a second per seed, 12x12 does not fit
// a 5 s budget). The seed loop below covers the rest inside each entry's
// deadline.
const Plan kPlan[] = {
    {"easy", "welcome", 4, 1},
    {"easy", "garden", 5, 1},
    {"easy", "meadow", 5, 2},
    {"easy", "stroll", 6, 1},
    {"easy", "sunrise", 6, 2},
    {"medium", "climb", 6, 1},
    {"medium", "ridge", 6, 2},
    {"medium", "canyon", 7, 1},
    {"medium", "plateau", 7, 2},
    {"medium", "summit", 7, 3},
    {"hard", "maze", 7, 1},
    {"hard", "labyrinth", 7, 2},
    {"hard", "vortex", 7, 3},
    {"hard", "abyss", 9, 1},
    {"hard", "tempest", 9, 2},
};

DifficultyLevel levelOf(const char* name) {
  if (std::string(name) == "easy") return DifficultyLevel::Easy;
  if (std::string(name) == "medium") return DifficultyLevel::Medium;
  return DifficultyLevel::Hard;
}

long long elapsedMs(const std::chrono::steady_clock::time_point& t0) {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now() - t0)
      .count();
}

// Tries the planned seed and following ones until the generator accepts
// a puzzle, or the per-entry deadline passes.
bool generate(const Plan& p, Board* out) {
  const auto t0 = std::chrono::steady_clock::now();
  for (unsigned int seed = p.seed; seed < p.seed + 200; ++seed) {
    if (elapsedMs(t0) > 60000) return false;
    GenerateOptions opts;
    opts.size = p.size;
    opts.target = levelOf(p.difficulty);
    opts.seed = seed;
    opts.timeLimitMs = 4000;
    GenerateOutcome res = kakuro::generatePuzzle(opts, nullptr);
    if (res.ok) {
      *out = std::move(res.puzzle);
      return true;
    }
  }
  return false;
}

// Parses the text back and requires exactly one solution; this is the
// same promise the bundled-puzzles test checks, made here too.
bool verify(const std::string& text) {
  std::string err;
  std::optional<Board> board = kakuro::parsePuzzleText(text, &err);
  if (!board.has_value()) return false;
  return kakuro::solvePuzzle(*board).result == kakuro::SolveResult::Unique;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2 || argc > 3) {
    std::cerr << "usage: bundle_puzzles <puzzles-dir> [--force]\n";
    return 2;
  }
  const fs::path dir = argv[1];
  const bool force = argc == 3 && std::string(argv[2]) == "--force";
  if (argc == 3 && !force) {
    std::cerr << "usage: bundle_puzzles <puzzles-dir> [--force]\n";
    return 2;
  }
  int failures = 0;
  for (const Plan& p : kPlan) {
    const fs::path file = dir / p.difficulty / (std::string(p.name) + ".kakuro");
    if (fs::exists(file) && !force) {
      std::cout << p.name << ": exists, keeping\n";
      continue;
    }
    Board board;
    if (!generate(p, &board)) {
      std::cerr << p.name << ": no puzzle found within the deadline\n";
      ++failures;
      continue;
    }
    const std::string text = kakuro::boardToText(board);
    if (!verify(text)) {
      std::cerr << p.name << ": generated puzzle failed the verify step\n";
      ++failures;
      continue;
    }
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);
    std::ofstream out(file);
    out << text;
    out.close();
    if (!out) {
      std::cerr << p.name << ": cannot write " << file.string() << "\n";
      ++failures;
      continue;
    }
    std::cout << p.name << ": wrote " << file.string() << "\n";
  }
  return failures == 0 ? 0 : 1;
}
