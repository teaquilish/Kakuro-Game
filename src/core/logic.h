#pragma once
// The logic engine: solves Kakuro step by step with techniques a person
// would use, and explains each step in plain language. Hints, the position
// check, the difficulty rating and step-by-step solve all build on it.
//
// Techniques (tagged by number for the analyzer):
//   1 - a cell with one candidate left; a run with exactly one fitting
//       combination (forced combination).
//   2 - a hidden single: a digit every combination of a run needs, and
//       only one cell there can take it.
//   3 - naked pairs and triples: digits locked to k cells in a run are
//       ruled out for the other cells of that run.
//   4 - run arrangement: every way the run can add up is listed; a way
//       that cannot be arranged on the cells' possible digits is crossed
//       out, and a digit no remaining arrangement can place leaves the
//       run's cells (this is stricter than intersecting the digit sets).
//   5 - overlapping sum comparison: two runs of equal length crossing in
//       one cell; whatever the crossing cell holds, the remaining cells
//       of both runs add up to the same total, so arrangement pairs that
//       do not fit rule digits out for the crossing cell and the sides.

#include <optional>
#include <string>
#include <vector>

#include "core/board.h"

namespace kakuro {

enum class LogicStepKind {
  ForcedDigit,     // this cell must be this digit
  RuledOutDigit,   // this digit cannot go in these cells
  RunCombination,  // this run has exactly one fitting combination
};

struct LogicStep {
  LogicStepKind kind = LogicStepKind::ForcedDigit;
  int technique = 1;               // 1..3, see above
  std::vector<int> cells;          // cells involved (for highlighting)
  int runIndex = -1;               // run the step is about
  // ForcedDigit:
  int cell = -1;
  int digit = 0;
  // RuledOutDigit:
  std::vector<int> ruledCells;     // cells the digit(s) are removed from
  std::vector<int> ruledDigits;    // digits removed (1 for a pair, 1..3 for triples)
  // RunCombination:
  uint16_t combinationMask = 0;    // the only fitting combination
  std::string reason;              // plain language, e.g. the spec's example
};

// Result of asking the engine for the next insight on a board.
struct LogicResult {
  // Informational steps observed while looking for a forced digit
  // (run combinations, ruled-out digits). Empty when nothing applies.
  std::vector<LogicStep> chain;
  // The first digit the engine can force, if any.
  std::optional<LogicStep> forced;
  // True when no technique makes progress on this board.
  bool stuck = false;
  // Non-empty when the position already breaks a rule or has no candidates.
  std::string problem;
};

// Runs the engine on `board` (entered digits stay fixed) and returns the
// next insight: either a forced digit (with the informational chain that
// led to it) or the chain alone, or stuck/problem.
LogicResult analyzeNext(const Board& board, size_t maxChain = 8);

// Base candidate digits for every empty white cell: the digits allowed by
// the combination masks of both of its runs, minus digits already used in
// those runs. Empty cells only; other cells get 0.
std::vector<uint16_t> baseCandidates(const Board& board);

// Stateful engine used internally (and by the difficulty analyzer).
class LogicEngine {
 public:
  explicit LogicEngine(const Board& board);

  // True when the entered digits already break a rule; *why gets a
  // plain-language description.
  bool broken(std::string* why) const;

  // Next step, or nullopt when no technique applies.
  std::optional<LogicStep> nextStep();

  // Applies a step to the engine state. ForcedDigit also writes the digit
  // to the engine's board copy; the caller decides what to do with it.
  void apply(const LogicStep& step);

  // True when every white cell has a digit.
  bool solved() const;

  const Board& board() const { return board_; }

 private:
  uint16_t runUsed(int runIndex) const;
  std::vector<uint16_t> validMasks(int runIndex) const;
  // Re-intersect the empty cells of one run with the digits still allowed
  // by its clue and the digits already placed in it.
  void shrinkRunPeers(int runIndex, int excludeCell);
  std::optional<LogicStep> trySingleCandidate();
  std::optional<LogicStep> tryUniqueCombination();
  std::optional<LogicStep> tryHiddenSingle();
  std::optional<LogicStep> tryNakedSubset();
  std::optional<LogicStep> tryRunArrangement();
  std::optional<LogicStep> tryOverlapSumComparison();
  // True when the digits of `mask` can be placed on `cells`, one digit
  // per cell, each digit in that cell's candidates.
  bool placeable(const std::vector<int>& cells, uint16_t mask) const;
  std::string runName(int runIndex) const;
  std::string cellName(int idx) const;
  std::string digitList(uint16_t mask) const;

  Board board_;
  std::vector<uint16_t> cand_;  // per cell; persistent, only ever shrinks
  bool brokenFlag_ = false;
};

// --- naming helpers shared with hints ---
std::string kakuroRunName(const Board& board, const Run& run);
std::string kakuroCellName(const Board& board, int idx);
std::string kakuroDigitList(uint16_t mask);

}  // namespace kakuro