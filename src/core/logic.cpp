#include "core/logic.h"

#include <sstream>

#include "core/combinations.h"
#include "core/rules.h"

namespace kakuro {
namespace {

uint16_t bitFor(int digit) {
  return static_cast<uint16_t>(1) << (digit - 1);
}
uint16_t bitsFor(const std::vector<int>& digits) {
  uint16_t m = 0;
  for (int d : digits) m = static_cast<uint16_t>(m | bitFor(d));
  return m;
}
bool isEmptyCell(const Board& board, int idx) {
  const Cell& c = board.cells()[static_cast<size_t>(idx)];
  return c.kind == CellKind::White && c.digit == 0;
}
// Capitalises the first letter, for descriptions that start a sentence.
std::string sentenceCase(std::string s) {
  if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') {
    s[0] = static_cast<char>(s[0] - 'a' + 'A');
  }
  return s;
}

}  // namespace

std::string kakuroRunName(const Board& board, const Run& run) {
  (void)board;
  return std::to_string(run.sum) + (run.horizontal ? "-across" : "-down");
}

std::string kakuroCellName(const Board& board, int idx) {
  // Clue-relative description, preferring the across run; every white
  // cell of a built board has both runs. The first cell of a run is named
  // by the direction its clue leads (across runs go right of the clue,
  // down runs below it); later cells count their position from the clue.
  int r = board.rowOf(idx);
  int c = board.colOf(idx);
  int ar = board.acrossRunOf(r, c);
  int dr = board.downRunOf(r, c);
  int chosen = (ar >= 0) ? ar : dr;
  if (chosen < 0) return "this cell";
  const Run& run = board.runs()[static_cast<size_t>(chosen)];
  for (size_t i = 0; i < run.cells.size(); ++i) {
    if (run.cells[i] != idx) continue;
    if (i == 0) {
      return "the cell " + std::string(run.horizontal ? "right of" : "below") +
             " the " + std::to_string(run.sum);
    }
    int pos = static_cast<int>(i) + 1;
    std::string ord = (pos == 2)   ? "2nd"
                      : (pos == 3) ? "3rd"
                                   : std::to_string(pos) + "th";
    return "the " + ord + " cell of the " + kakuroRunName(board, run);
  }
  return "this cell";  // unreachable: idx is a cell of the chosen run
}

std::string kakuroDigitList(uint16_t mask) {
  std::string out;
  for (int d : maskToDigits(mask)) {
    if (!out.empty()) out += ", ";
    out += std::to_string(d);
  }
  return out;
}

std::vector<uint16_t> baseCandidates(const Board& board) {
  size_t n = board.cells().size();
  std::vector<uint16_t> cand(n, 0);
  for (int idx = 0; idx < static_cast<int>(n); ++idx) {
    if (!isEmptyCell(board, idx)) continue;
    int r = board.rowOf(idx);
    int c = board.colOf(idx);
    int ar = board.acrossRunOf(r, c);
    int dr = board.downRunOf(r, c);
    const Run& a = board.runs()[static_cast<size_t>(ar)];
    const Run& d = board.runs()[static_cast<size_t>(dr)];
    uint16_t usedA = 0;
    uint16_t usedD = 0;
    for (int x : a.cells) {
      int dg = board.cells()[static_cast<size_t>(x)].digit;
      if (dg > 0) usedA = static_cast<uint16_t>(usedA | bitFor(dg));
    }
    for (int x : d.cells) {
      int dg = board.cells()[static_cast<size_t>(x)].digit;
      if (dg > 0) usedD = static_cast<uint16_t>(usedD | bitFor(dg));
    }
    uint16_t ca = allowedDigitsForRun(a.sum, static_cast<int>(a.cells.size()), usedA);
    uint16_t cd = allowedDigitsForRun(d.sum, static_cast<int>(d.cells.size()), usedD);
    cand[static_cast<size_t>(idx)] =
        static_cast<uint16_t>(ca & ~usedA & cd & ~usedD);
  }
  return cand;
}

LogicEngine::LogicEngine(const Board& board) : board_(board), cand_(baseCandidates(board)) {
  for (int idx = 0; idx < static_cast<int>(cand_.size()); ++idx) {
    if (isEmptyCell(board, idx) && cand_[static_cast<size_t>(idx)] == 0) {
      brokenFlag_ = true;
      break;
    }
  }
}

uint16_t LogicEngine::runUsed(int runIndex) const {
  const Run& run = board_.runs()[static_cast<size_t>(runIndex)];
  uint16_t used = 0;
  for (int idx : run.cells) {
    int d = board_.cells()[static_cast<size_t>(idx)].digit;
    if (d > 0) used = static_cast<uint16_t>(used | bitFor(d));
  }
  return used;
}

std::vector<uint16_t> LogicEngine::validMasks(int runIndex) const {
  const Run& run = board_.runs()[static_cast<size_t>(runIndex)];
  uint16_t used = runUsed(runIndex);
  std::vector<uint16_t> out;
  for (uint16_t m : combinationsFor(run.sum, static_cast<int>(run.cells.size()))) {
    if ((m & used) == used) out.push_back(m);
  }
  return out;
}

bool LogicEngine::broken(std::string* why) const {
  if (why) why->clear();
  for (const Run& run : board_.runs()) {
    RunStatus s = runStatus(board_, run);
    if (s == RunStatus::Duplicate) {
      if (why) *why = "The " + kakuroRunName(board_, run) +
                      " has the same digit twice.";
      return true;
    }
    if (s == RunStatus::SumTooLarge) {
      if (why) *why = "The digits entered in the " + kakuroRunName(board_, run) +
                      " already add up to more than " + std::to_string(run.sum) + ".";
      return true;
    }
    if (s == RunStatus::WrongSum) {
      if (why) *why = "The " + kakuroRunName(board_, run) +
                      " is full but its digits do not add up to " +
                      std::to_string(run.sum) + ".";
      return true;
    }
  }
  if (brokenFlag_) {
    for (int idx = 0; idx < static_cast<int>(board_.cells().size()); ++idx) {
      if (isEmptyCell(board_, idx) && cand_[static_cast<size_t>(idx)] == 0) {
        if (why) {
          *why = sentenceCase(kakuroCellName(board_, idx)) +
                 " has no possible digit left with the current entries.";
        }
        return true;
      }
    }
  }
  // A run whose combinations are all ruled out by the entered digits.
  for (int ri = 0; ri < static_cast<int>(board_.runs().size()); ++ri) {
    const Run& run = board_.runs()[static_cast<size_t>(ri)];
    bool hasEmpty = false;
    for (int idx : run.cells) {
      if (isEmptyCell(board_, idx)) hasEmpty = true;
    }
    if (!hasEmpty) continue;
    if (validMasks(ri).empty()) {
      if (why) {
        *why = "The " + kakuroRunName(board_, run) +
               " cannot be completed with the current digits.";
      }
      return true;
    }
  }
  return false;
}

bool LogicEngine::solved() const {
  for (const Cell& c : board_.cells()) {
    if (c.kind == CellKind::White && c.digit == 0) return false;
  }
  return true;
}

std::string LogicEngine::runName(int runIndex) const {
  return kakuroRunName(board_, board_.runs()[static_cast<size_t>(runIndex)]);
}

std::string LogicEngine::cellName(int idx) const {
  return kakuroCellName(board_, idx);
}

std::string LogicEngine::digitList(uint16_t mask) const {
  return kakuroDigitList(mask);
}

std::optional<LogicStep> LogicEngine::nextStep() {
  if (brokenFlag_ || solved()) return std::nullopt;
  if (auto s = trySingleCandidate()) return s;
  if (auto s = tryUniqueCombination()) return s;
  if (auto s = tryHiddenSingle()) return s;
  if (auto s = tryNakedSubset()) return s;
  if (auto s = tryRunArrangement()) return s;
  if (auto s = tryOverlapSumComparison()) return s;
  return std::nullopt;
}

std::optional<LogicStep> LogicEngine::trySingleCandidate() {
  for (int idx = 0; idx < static_cast<int>(board_.cells().size()); ++idx) {
    if (!isEmptyCell(board_, idx)) continue;
    uint16_t cand = cand_[static_cast<size_t>(idx)];
    if (maskPopcount(cand) != 1) continue;
    int digit = maskPopcount(static_cast<uint16_t>(cand - 1)) + 1;
    int r = board_.rowOf(idx);
    int c = board_.colOf(idx);
    int ar = board_.acrossRunOf(r, c);
    int dr = board_.downRunOf(r, c);
    auto masksA = validMasks(ar);
    auto masksD = validMasks(dr);
    LogicStep step;
    step.kind = LogicStepKind::ForcedDigit;
    step.technique = 1;
    step.cell = idx;
    step.digit = digit;
    step.cells = {idx};
    step.runIndex = (masksA.size() <= masksD.size()) ? ar : dr;
    std::ostringstream reason;
    int quoted = step.runIndex;
    int other = (quoted == ar) ? dr : ar;
    auto quotedMasks = (quoted == ar) ? masksA : masksD;
    auto otherMasks = (quoted == ar) ? masksD : masksA;
    if (quotedMasks.size() == 1) {
      reason << "The " << runName(quoted) << " can only be "
             << digitList(quotedMasks[0]) << ". ";
      reason << sentenceCase(cellName(idx)) << " is one of them; ";
      if (otherMasks.size() == 1) {
        reason << "the " << runName(other) << " can only be "
               << digitList(otherMasks[0]) << ", and ";
      }
      reason << digit << " is the only digit left for it, so it is " << digit
             << ".";
    } else {
      // The quoted run is the more constrained one, so the other one has
      // at least as many combinations.
      reason << "The " << runName(quoted) << " allows " << quotedMasks.size()
             << " combinations and the " << runName(other) << " "
             << otherMasks.size() << ". ";
      reason << sentenceCase(cellName(idx)) << " sits in both; " << digit
             << " is the only digit left for it, so it is " << digit << ".";
    }
    step.reason = reason.str();
    return step;
  }
  return std::nullopt;
}

std::optional<LogicStep> LogicEngine::tryUniqueCombination() {
  for (int ri = 0; ri < static_cast<int>(board_.runs().size()); ++ri) {
    const Run& run = board_.runs()[static_cast<size_t>(ri)];
    auto masks = validMasks(ri);
    if (masks.size() != 1) continue;
    std::vector<int> empty;
    for (int idx : run.cells) {
      if (isEmptyCell(board_, idx)) empty.push_back(idx);
    }
    if (empty.size() < 2) continue;  // a single empty cell is handled above
    uint16_t mask = masks[0];
    bool changed = false;
    for (int idx : empty) {
      uint16_t& cand = cand_[static_cast<size_t>(idx)];
      if ((cand & static_cast<uint16_t>(~mask)) != 0) {
        cand = static_cast<uint16_t>(cand & mask);
        changed = true;
        if (cand == 0) brokenFlag_ = true;
      }
    }
    if (!changed) continue;
    LogicStep step;
    step.kind = LogicStepKind::RunCombination;
    step.technique = 1;
    step.runIndex = ri;
    step.cells = empty;
    step.combinationMask = mask;
    std::ostringstream reason;
    reason << "The " << runName(ri) << " can only be " << digitList(mask)
           << ", so its empty cells must hold exactly those digits.";
    step.reason = reason.str();
    return step;
  }
  return std::nullopt;
}

void LogicEngine::shrinkRunPeers(int runIndex, int excludeCell) {
  const Run& run = board_.runs()[static_cast<size_t>(runIndex)];
  uint16_t used = runUsed(runIndex);
  uint16_t allowed = allowedDigitsForRun(
      run.sum, static_cast<int>(run.cells.size()), used);
  allowed = static_cast<uint16_t>(allowed & ~used);
  for (int idx : run.cells) {
    if (idx == excludeCell || !isEmptyCell(board_, idx)) continue;
    cand_[static_cast<size_t>(idx)] =
        static_cast<uint16_t>(cand_[static_cast<size_t>(idx)] & allowed);
    if (cand_[static_cast<size_t>(idx)] == 0) brokenFlag_ = true;
  }
}

void LogicEngine::apply(const LogicStep& step) {
  switch (step.kind) {
    case LogicStepKind::ForcedDigit: {
      int r = board_.rowOf(step.cell);
      int c = board_.colOf(step.cell);
      board_.cell(r, c).digit = step.digit;
      shrinkRunPeers(board_.acrossRunOf(r, c), step.cell);
      shrinkRunPeers(board_.downRunOf(r, c), step.cell);
      break;
    }
    case LogicStepKind::RuledOutDigit: {
      uint16_t bits = bitsFor(step.ruledDigits);
      for (int idx : step.ruledCells) {
        cand_[static_cast<size_t>(idx)] =
            static_cast<uint16_t>(cand_[static_cast<size_t>(idx)] & ~bits);
        if (cand_[static_cast<size_t>(idx)] == 0) brokenFlag_ = true;
      }
      break;
    }
    case LogicStepKind::RunCombination: {
      for (int idx : step.cells) {
        if (!isEmptyCell(board_, idx)) continue;
        cand_[static_cast<size_t>(idx)] =
            static_cast<uint16_t>(cand_[static_cast<size_t>(idx)] & step.combinationMask);
        if (cand_[static_cast<size_t>(idx)] == 0) brokenFlag_ = true;
      }
      break;
    }
  }
}

LogicResult analyzeNext(const Board& board, size_t maxChain) {
  LogicResult result;
  LogicEngine engine(board);
  std::string why;
  if (engine.broken(&why)) {
    result.stuck = true;
    result.problem = why;
    return result;
  }
  while (result.chain.size() < maxChain) {
    auto step = engine.nextStep();
    if (!step) break;
    if (step->kind == LogicStepKind::ForcedDigit) {
      result.forced = *step;
      return result;
    }
    result.chain.push_back(*step);
    engine.apply(*step);
    std::string why2;
    if (engine.broken(&why2)) {
      result.stuck = true;
      result.problem = why2;
      return result;
    }
  }
  if (!result.forced.has_value()) result.stuck = result.chain.empty();
  return result;
}

}  // namespace kakuro