#include "core/parser.h"

#include <cctype>
#include <fstream>
#include <sstream>
#include <vector>

namespace kakuro {
namespace {

struct Token {
  CellKind kind = CellKind::Black;
  int down = 0;
  int across = 0;
};

// Parses one token such as "#", "." or "4\16". Returns false on unknown form.
bool parseToken(const std::string& tok, Token* out, std::string* error, int line, int col) {
  auto fail = [&](const std::string& msg) {
    if (error) {
      *error = "line " + std::to_string(line) + " column " + std::to_string(col) + ": " + msg;
    }
    return false;
  };
  if (tok == "#") {
    out->kind = CellKind::Black;
    return true;
  }
  if (tok == ".") {
    out->kind = CellKind::White;
    return true;
  }
  size_t slash = tok.find('\\');
  if (slash == std::string::npos) {
    return fail("unknown token \"" + tok + "\" (expected #, . or a clue like 4\\16)");
  }
  std::string downStr = tok.substr(0, slash);
  std::string acrossStr = tok.substr(slash + 1);
  auto parseSum = [](const std::string& s, int* value) -> bool {
    if (s.empty()) return true;  // absent side is allowed
    for (char ch : s) {
      if (!std::isdigit(static_cast<unsigned char>(ch))) return false;
    }
    // Reject redundant leading zeros to keep the format unambiguous.
    if (s.size() > 1 && s[0] == '0') return false;
    long v = 0;
    for (char ch : s) v = v * 10 + (ch - '0');
    if (v > 1000000) return false;
    *value = static_cast<int>(v);
    return true;
  };
  if (!parseSum(downStr, &out->down) || !parseSum(acrossStr, &out->across)) {
    return fail("malformed clue token \"" + tok + "\"");
  }
  if (out->down == 0 && out->across == 0) {
    return fail("clue token \"" + tok + "\" has no sum on either side");
  }
  out->kind = CellKind::Clue;
  return true;
}

std::vector<std::string> splitLines(const std::string& text) {
  std::vector<std::string> lines;
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    lines.push_back(line);
  }
  return lines;
}

std::vector<std::string> splitCells(const std::string& line) {
  std::vector<std::string> toks;
  std::istringstream in(line);
  std::string tok;
  while (in >> tok) toks.push_back(tok);
  return toks;
}

}  // namespace

std::optional<Board> parsePuzzleText(const std::string& text, std::string* error) {
  if (error) error->clear();
  std::vector<std::vector<Token>> rows;
  int lineNumber = 0;
  int firstContentLine = 0;
  for (const std::string& raw : splitLines(text)) {
    ++lineNumber;
    // Skip comments and blank lines.
    size_t first = raw.find_first_not_of(" \t");
    if (first == std::string::npos || raw[first] == ';') continue;
    std::vector<std::string> toks = splitCells(raw);
    if (toks.empty()) continue;
    if (firstContentLine == 0) firstContentLine = lineNumber;
    if (!rows.empty() && static_cast<int>(toks.size()) != static_cast<int>(rows[0].size())) {
      if (error) {
        *error = "line " + std::to_string(lineNumber) + " has " +
                 std::to_string(toks.size()) + " cells but line " +
                 std::to_string(firstContentLine) + " has " +
                 std::to_string(rows[0].size()) +
                 " cells; all rows must have the same length";
      }
      return std::nullopt;
    }
    std::vector<Token> row;
    row.reserve(toks.size());
    for (size_t i = 0; i < toks.size(); ++i) {
      Token tok;
      if (!parseToken(toks[i], &tok, error, lineNumber, static_cast<int>(i) + 1)) {
        return std::nullopt;
      }
      row.push_back(tok);
    }
    rows.push_back(std::move(row));
  }

  if (rows.empty()) {
    if (error) *error = "puzzle is empty";
    return std::nullopt;
  }
  int rowsN = static_cast<int>(rows.size());
  int colsN = static_cast<int>(rows[0].size());
  if (rowsN > kMaxDim || colsN > kMaxDim) {
    if (error) {
      *error = "grid is " + std::to_string(rowsN) + "x" + std::to_string(colsN) +
               "; maximum size is " + std::to_string(kMaxDim) + "x" + std::to_string(kMaxDim);
    }
    return std::nullopt;
  }

  Board board(rowsN, colsN);
  for (int r = 0; r < rowsN; ++r) {
    for (int c = 0; c < colsN; ++c) {
      const Token& tok = rows[r][c];
      Cell& cell = board.cell(r, c);
      cell.kind = tok.kind;
      cell.clueDown = tok.down;
      cell.clueAcross = tok.across;
    }
  }

  std::string buildError;
  if (!board.buildRuns(&buildError)) {
    if (error) *error = buildError;
    return std::nullopt;
  }
  return board;
}

std::optional<Board> parsePuzzleFile(const std::string& path, std::string* error) {
  if (error) error->clear();
  std::ifstream in(path);
  if (!in) {
    if (error) *error = "cannot open puzzle file: " + path;
    return std::nullopt;
  }
  std::ostringstream buf;
  buf << in.rdbuf();
  return parsePuzzleText(buf.str(), error);
}

}  // namespace kakuro