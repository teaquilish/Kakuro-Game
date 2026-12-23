// Every puzzle shipped in puzzles/ must parse and have exactly one
// solution — the promise the whole game makes to the player. The
// directory comes from the build (KAKURO_PUZZLES_DIR), so the test runs
// against the repository's puzzles, wherever they are checked out.

#include <filesystem>
#include <string>

#include "core/parser.h"
#include "core/solver.h"
#include "test_framework.h"

namespace fs = std::filesystem;

#ifndef KAKURO_PUZZLES_DIR
#error "KAKURO_PUZZLES_DIR must be defined by the build"
#endif

namespace {

const char* kDir = KAKURO_PUZZLES_DIR;

void checkOne(const fs::path& file) {
  std::string err;
  auto board = kakuro::parsePuzzleFile(file.string(), &err);
  CHECK_MSG(board.has_value(), file.string() + ": parse failed: " + err);
  if (!board.has_value()) return;
  auto outcome = kakuro::solvePuzzle(*board);
  CHECK_MSG(outcome.result == kakuro::SolveResult::Unique,
            file.string() + ": solution count is not exactly one");
}

void testBundledPuzzlesParseAndAreUnique() {
  int total = 0;
  int easy = 0, medium = 0, hard = 0;
  for (const char* difficulty : {"easy", "medium", "hard"}) {
    const fs::path dir = fs::path(kDir) / difficulty;
    if (!fs::is_directory(dir)) {
      CHECK_MSG(false, std::string(kDir) + "/" + difficulty +
                               " is missing");
      continue;
    }
    for (const auto& entry : fs::directory_iterator(dir)) {
      if (entry.path().extension() != ".kakuro") continue;
      ++total;
      checkOne(entry.path());
      if (std::string(difficulty) == "easy") ++easy;
      else if (std::string(difficulty) == "medium") ++medium;
      else ++hard;
    }
  }
  CHECK_MSG(total >= 15, "bundled puzzles: only " +
                                 std::to_string(total) + " found");
  CHECK_MSG(easy >= 5, "only " + std::to_string(easy) + " easy puzzles");
  CHECK_MSG(medium >= 5,
                "only " + std::to_string(medium) + " medium puzzles");
  CHECK_MSG(hard >= 5, "only " + std::to_string(hard) + " hard puzzles");
}

}  // namespace

int main() {
  tf::currentSuite() = "bundled puzzles";
  RUN_TEST(testBundledPuzzlesParseAndAreUnique);
  return tf::summary();
}
