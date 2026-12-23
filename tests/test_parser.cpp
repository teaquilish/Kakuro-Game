// Tests for board construction and the puzzle file parser.
#include <string>

#include "core/board.h"
#include "core/parser.h"
#include "test_framework.h"

using kakuro::Board;
using kakuro::CellKind;

namespace {

void parseOk(const std::string& text) {
  std::string err;
  auto board = kakuro::parsePuzzleText(text, &err);
  CHECK_MSG(board.has_value(), err);
}

void parseFails(const std::string& text, const std::string& mustContain) {
  std::string err;
  auto board = kakuro::parsePuzzleText(text, &err);
  CHECK_MSG(!board.has_value(), "expected parse failure for:\n" + text);
  if (board.has_value()) return;
  CHECK_MSG(err.find(mustContain) != std::string::npos,
            "error was: " + err + "\nexpected it to contain: " + mustContain);
}

void testKnownUniquePuzzle() {
  // Exact test case from the spec: unique solution, row 1 = 1 2, row 2 = 3 1.
  const std::string text = "# 4\\ 3\\\n\\3 . .\n\\4 . .\n";
  std::string err;
  auto board = kakuro::parsePuzzleText(text, &err);
  CHECK_MSG(board.has_value(), err);
  if (!board.has_value()) return;
  CHECK_EQ(board->rows(), 3);
  CHECK_EQ(board->cols(), 3);
  CHECK_EQ(board->whiteCellCount(), 4);
  CHECK_EQ(board->runs().size(), 4u);
  CHECK_EQ(board->acrossRuns().size(), 2u);
  CHECK_EQ(board->downRuns().size(), 2u);
  CHECK_EQ(board->acrossRuns()[0].sum, 3);
  CHECK_EQ(board->acrossRuns()[1].sum, 4);
  CHECK_EQ(board->downRuns()[0].sum, 4);
  CHECK_EQ(board->downRuns()[1].sum, 3);
  // Row 1 across run covers (1,1) and (1,2).
  CHECK_EQ(board->acrossRuns()[0].cells.size(), 2u);
  CHECK_EQ(board->acrossRuns()[0].cells[0], board->index(1, 1));
  CHECK_EQ(board->acrossRuns()[0].cells[1], board->index(1, 2));
  // Clue cell at (0,1) holds down=4 and no across clue.
  CHECK(board->cell(0, 1).kind == CellKind::Clue);
  CHECK_EQ(board->cell(0, 1).clueDown, 4);
  CHECK_EQ(board->cell(0, 1).clueAcross, 0);
  CHECK(board->cell(0, 0).kind == CellKind::Black);
}

void testKnownMultiplePuzzle() {
  // Exact test case from the spec: two solutions. Parsing must succeed;
  // the solver test (phase 3) checks the "multiple" result.
  parseOk("# 3\\ 3\\\n\\3 . .\n\\3 . .\n");
}

void testKnownInvalidSum() {
  // Exact test case from the spec: two cells cannot sum to 2.
  parseFails("# 4\\ 2\\\n\\3 . .\n\\3 . .\n", "impossible");
}

void testCommentsAndBlankLines() {
  std::string err;
  auto board = kakuro::parsePuzzleText(
      "; a comment\n\n# 4\\ 3\\\n\\3 . .\n\\4 . .\n; trailing\n", &err);
  CHECK_MSG(board.has_value(), err);
  if (board.has_value()) CHECK_EQ(board->rows(), 3);
}

void testClueVariants() {
  // Down-only clue "16\" with two white cells below it, plus across-only
  // clues "\11" and "\7" to the left of white cells.
  std::string err;
  auto a = kakuro::parsePuzzleText("# # # #\n# 16\\ 3\\ #\n\\11 . . #\n\\7 . . #\n", &err);
  CHECK_MSG(a.has_value(), err);
  if (a.has_value()) {
    CHECK_EQ(a->cell(1, 1).clueDown, 16);
    CHECK_EQ(a->cell(1, 1).clueAcross, 0);
    CHECK_EQ(a->cell(2, 0).clueDown, 0);
    CHECK_EQ(a->cell(2, 0).clueAcross, 11);
    CHECK_EQ(a->cell(3, 0).clueAcross, 7);
    CHECK_EQ(a->cell(1, 2).clueDown, 3);
  }
  // Both sides: "4\16" is down 4 and across 16.
  auto b = kakuro::parsePuzzleText("# # 7\\ 8\\\n# 4\\16 . .\n\\6 . . .\n\\8 . . #\n", &err);
  CHECK_MSG(b.has_value(), err);
  if (b.has_value()) {
    CHECK_EQ(b->cell(1, 1).clueDown, 4);
    CHECK_EQ(b->cell(1, 1).clueAcross, 16);
  }
}

void testBothSidesClue() {
  std::string err;
  auto board = kakuro::parsePuzzleText("# # 7\\ 8\\\n# 4\\16 . .\n\\6 . . .\n\\8 . . #\n", &err);
  CHECK_MSG(board.has_value(), err);
  if (board.has_value()) {
    CHECK_EQ(board->cell(1, 1).clueDown, 4);
    CHECK_EQ(board->cell(1, 1).clueAcross, 16);
  }
}

void testRowLengthMismatch() {
  parseFails("# .\n# . .\n", "same length");
}

void testUnknownToken() {
  parseFails("# x\n\\3 . .\n\\4 . .\n", "unknown token");
  parseFails("# 4.3\n", "unknown token");
  parseFails("# 4|3\n", "unknown token");
}

void testBareBackslash() {
  parseFails("# \\\n", "no sum on either side");
}

void testRunLengthOne() {
  // A single white cell between black cells: across run of length 1.
  parseFails("# # # #\n# \\3 . #\n# # # #\n", "run of 1 cells");
}

void testRunTooLong() {
  // Ten white cells in a row: run of length 10.
  std::string row0;
  for (int i = 0; i < 11; ++i) row0 += (i ? " #" : "#");
  std::string row = "\\100";
  for (int i = 0; i < 10; ++i) row += " .";
  parseFails(row0 + "\n" + row + "\n", "run of 10 cells");
}

void testRunWithoutClue() {
  // White cell with an across clue but no down clue above it.
  parseFails("# # # #\n\\3 . . #\n", "no down clue");
  // White cell in column 0 has nothing to its left.
  parseFails("# # #\n. . .\n\\7 . .\n", "no across clue");
}

void testClueWithoutRun() {
  // Across clue at the last column: no cells to its right.
  parseFails("# #\n# \\5\n", "run of 0 cells");
  // Clue whose run is only one long.
  parseFails("# # # #\n# \\5 . #\n# # # #\n", "run of 1 cells");
  // Down clue at the bottom row.
  parseFails("# #\n5\\ #\n# #\n", "run of 0 cells");
}

void testImpossibleSums() {
  // Sum too small for 2 cells: minimum is 1+2=3, grid otherwise valid.
  parseFails("# # # #\n# 16\\ 2\\ #\n\\11 . . #\n\\7 . . #\n", "impossible");
  // Sum too large for 2 cells: maximum is 9+8=17.
  parseFails("# # # #\n# 16\\ 3\\ #\n\\20 . . #\n\\7 . . #\n", "impossible");
}

void testEmptyPuzzle() {
  parseFails("", "empty");
  parseFails("; only a comment\n", "empty");
}

void testGridTooLarge() {
  std::string text;
  for (int r = 0; r <= kakuro::kMaxDim; ++r) {
    text += "#";
    for (int c = 1; c <= kakuro::kMaxDim; ++c) text += " #";
    text += "\n";
  }
  parseFails(text, "maximum size");
}

void testSaveRoundTrip() {
  std::string err;
  auto board = kakuro::parsePuzzleText("# 4\\ 3\\\n\\3 . .\n\\4 . .\n", &err);
  CHECK_MSG(board.has_value(), err);
  if (!board.has_value()) return;
  std::string text = kakuro::boardToText(*board);
  auto reparsed = kakuro::parsePuzzleText(text, &err);
  CHECK_MSG(reparsed.has_value(), err);
  if (!reparsed.has_value()) return;
  CHECK_EQ(reparsed->rows(), board->rows());
  CHECK_EQ(reparsed->cols(), board->cols());
  CHECK_EQ(reparsed->runs().size(), board->runs().size());
  // The round trip must preserve every clue.
  for (int r = 0; r < board->rows(); ++r) {
    for (int c = 0; c < board->cols(); ++c) {
      CHECK_EQ(reparsed->cell(r, c).kind, board->cell(r, c).kind);
      CHECK_EQ(reparsed->cell(r, c).clueDown, board->cell(r, c).clueDown);
      CHECK_EQ(reparsed->cell(r, c).clueAcross, board->cell(r, c).clueAcross);
    }
  }
}

void testSaveWithDigits() {
  // boardToText writes the puzzle format: white cells stay "." even when
  // digits are entered (game state serialization is separate, phase 4).
  std::string err;
  auto board = kakuro::parsePuzzleText("# 4\\ 3\\\n\\3 . .\n\\4 . .\n", &err);
  CHECK_MSG(board.has_value(), err);
  if (!board.has_value()) return;
  board->cell(1, 1).digit = 1;
  board->cell(1, 2).digit = 2;
  std::string text = kakuro::boardToText(*board);
  CHECK_MSG(text.find("1 2") == std::string::npos, text);
  CHECK_MSG(text.find(". .") != std::string::npos, text);
  auto reparsed = kakuro::parsePuzzleText(text, &err);
  CHECK_MSG(reparsed.has_value(), err);
  if (reparsed.has_value()) CHECK_EQ(reparsed->cell(1, 1).digit, 0);
}

}  // namespace

int main() {
  tf::currentSuite() = "parser tests";
  RUN_TEST(testKnownUniquePuzzle);
  RUN_TEST(testKnownMultiplePuzzle);
  RUN_TEST(testKnownInvalidSum);
  RUN_TEST(testCommentsAndBlankLines);
  RUN_TEST(testClueVariants);
  RUN_TEST(testBothSidesClue);
  RUN_TEST(testRowLengthMismatch);
  RUN_TEST(testUnknownToken);
  RUN_TEST(testBareBackslash);
  RUN_TEST(testRunLengthOne);
  RUN_TEST(testRunTooLong);
  RUN_TEST(testRunWithoutClue);
  RUN_TEST(testClueWithoutRun);
  RUN_TEST(testImpossibleSums);
  RUN_TEST(testEmptyPuzzle);
  RUN_TEST(testGridTooLarge);
  RUN_TEST(testSaveRoundTrip);
  RUN_TEST(testSaveWithDigits);
  return tf::summary();
}