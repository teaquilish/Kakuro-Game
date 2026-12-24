// Techniques 2 to 5 of the logic engine, kept in their own file so
// logic.cpp stays small. They find hidden singles, naked subsets, run
// arrangements and overlapping-sum comparisons; the cheap technique 1
// keeps firing on the narrowed candidates afterwards.
#include <algorithm>
#include <functional>
#include <sstream>
#include <vector>

#include "core/combinations.h"
#include "core/logic.h"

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

uint16_t usedDigits(const Board& board, const Run& run) {
  uint16_t used = 0;
  for (int idx : run.cells) {
    int d = board.cells()[static_cast<size_t>(idx)].digit;
    if (d > 0) used = static_cast<uint16_t>(used | bitFor(d));
  }
  return used;
}

// Does some arrangement of sum `s` avoid digit `x`?
bool avoidsDigit(const std::vector<std::vector<uint16_t>>& bySum, int s,
                 uint16_t bit) {
  if (s < 0 || s >= static_cast<int>(bySum.size())) return false;
  for (uint16_t m : bySum[static_cast<size_t>(s)]) {
    if ((m & bit) == 0) return true;
  }
  return false;
}

// Clue-relative description of idx inside `run`: the first cell is named
// by the direction its clue leads (across runs go right of the clue, down
// runs below it); later cells count their position from the clue ("2nd",
// "3rd", ...).
std::string cellNameInRun(const Board& board, const Run& run, int idx) {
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
  return "this cell";  // callers only pass cells of the run
}
// Capitalises the first letter, for descriptions that start a sentence.
std::string sentenceCase(std::string s) {
  if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') {
    s[0] = static_cast<char>(s[0] - 'a' + 'A');
  }
  return s;
}

}  // namespace

bool LogicEngine::placeable(const std::vector<int>& cells,
                            uint16_t mask) const {
  std::vector<int> digits = maskToDigits(mask);
  std::vector<char> taken(cells.size(), 0);
  std::function<bool(size_t)> rec = [&](size_t k) -> bool {
    if (k == digits.size()) return true;
    for (size_t j = 0; j < cells.size(); ++j) {
      if (taken[j]) continue;
      if ((cand_[static_cast<size_t>(cells[j])] & bitFor(digits[k])) == 0)
        continue;
      taken[j] = 1;
      if (rec(k + 1)) return true;
      taken[j] = 0;
    }
    return false;
  };
  return rec(0);
}

std::optional<LogicStep> LogicEngine::tryHiddenSingle() {
  for (int ri = 0; ri < static_cast<int>(board_.runs().size()); ++ri) {
    const Run& run = board_.runs()[static_cast<size_t>(ri)];
    auto masks = validMasks(ri);
    if (masks.size() < 2) continue;  // unique combination handled above
    uint16_t common = masks[0];
    for (uint16_t m : masks) common = static_cast<uint16_t>(common & m);
    if (common == 0) continue;
    for (int d : maskToDigits(common)) {
      uint16_t bit = bitFor(d);
      std::vector<int> holders;
      for (int idx : run.cells) {
        if (!isEmptyCell(board_, idx)) continue;
        if (cand_[static_cast<size_t>(idx)] & bit) holders.push_back(idx);
      }
      if (holders.size() != 1) continue;
      LogicStep step;
      step.kind = LogicStepKind::ForcedDigit;
      step.technique = 2;
      step.cell = holders[0];
      step.digit = d;
      step.cells = {holders[0]};
      step.runIndex = ri;
      std::ostringstream reason;
      reason << "Every combination of the " << runName(ri) << " includes " << d
             << ", and " << cellNameInRun(board_, run, holders[0])
             << " is the only cell there that can take it, so it is " << d
             << ".";
      step.reason = reason.str();
      return step;
    }
  }
  return std::nullopt;
}

std::optional<LogicStep> LogicEngine::tryNakedSubset() {
  for (int ri = 0; ri < static_cast<int>(board_.runs().size()); ++ri) {
    const Run& run = board_.runs()[static_cast<size_t>(ri)];
    std::vector<int> empty;
    for (int idx : run.cells) {
      if (isEmptyCell(board_, idx)) empty.push_back(idx);
    }
    if (empty.size() < 2) continue;

    // Every group of 2 or 3 empty cells (all combinations, not just
    // neighbouring ones; a run holds at most 9 cells).
    std::vector<std::vector<int>> groups;
    for (size_t i = 0; i < empty.size(); ++i) {
      for (size_t j = i + 1; j < empty.size(); ++j) {
        groups.push_back({empty[i], empty[j]});
        for (size_t k = j + 1; k < empty.size(); ++k) {
          groups.push_back({empty[i], empty[j], empty[k]});
        }
      }
    }

    for (const std::vector<int>& group : groups) {
      // The group holds exactly `group.size()` digits between them when
      // every candidate set fits inside their union and the union has that
      // many digits. Those digits are then locked to the group (naked
      // pair / triple) and ruled out for the run's other cells.
      uint16_t unionMask = 0;
      bool fits = true;
      for (int idx : group) {
        uint16_t cand = cand_[static_cast<size_t>(idx)];
        if (maskPopcount(cand) > static_cast<int>(group.size())) {
          fits = false;
          break;
        }
        unionMask = static_cast<uint16_t>(unionMask | cand);
      }
      if (!fits || maskPopcount(unionMask) != static_cast<int>(group.size())) {
        continue;
      }
      std::vector<int> ruled;
      for (int idx : empty) {
        bool inGroup = std::find(group.begin(), group.end(), idx) != group.end();
        if (!inGroup && (cand_[static_cast<size_t>(idx)] & unionMask) != 0) {
          ruled.push_back(idx);
        }
      }
      if (ruled.empty()) continue;

      LogicStep step;
      step.kind = LogicStepKind::RuledOutDigit;
      step.technique = 3;
      step.runIndex = ri;
      step.cells = group;
      for (int idx : ruled) step.cells.push_back(idx);
      step.ruledCells = ruled;
      step.ruledDigits = maskToDigits(unionMask);
      std::ostringstream reason;
      for (size_t j = 0; j < group.size(); ++j) {
        if (j > 0) reason << (j + 1 == group.size() ? " and " : ", ");
        std::string name = cellNameInRun(board_, run, group[j]);
        reason << (j == 0 ? sentenceCase(name) : name);
      }
      reason << " can only be " << digitList(unionMask)
             << "; together they must hold exactly those digits, so no "
             << "other cell of the " << runName(ri) << " can be "
             << digitList(unionMask) << ".";
      step.reason = reason.str();
      return step;
    }
  }
  return std::nullopt;
}

std::optional<LogicStep> LogicEngine::tryRunArrangement() {
  for (int ri = 0; ri < static_cast<int>(board_.runs().size()); ++ri) {
    const Run& run = board_.runs()[static_cast<size_t>(ri)];
    if (run.cells.size() < 2) continue;
    std::vector<int> empty;
    for (int idx : run.cells) {
      if (isEmptyCell(board_, idx)) empty.push_back(idx);
    }
    if (empty.size() < 2) continue;
    std::vector<uint16_t> masks = validMasks(ri);
    if (masks.size() < 2) continue;  // technique 1 handles one combination
    uint16_t used = usedDigits(board_, run);

    // Cross out the ways of adding up that cannot be arranged on the
    // cells' possible digits.
    std::vector<uint16_t> alive;
    for (uint16_t m : masks) {
      if (placeable(empty, static_cast<uint16_t>(m & ~used)))
        alive.push_back(m);
    }
    if (alive.empty()) continue;  // no insight; the position stays stuck

    // A single remaining arrangement forces the run's empty cells.
    if (alive.size() == 1) {
      LogicStep step;
      step.kind = LogicStepKind::RunCombination;
      step.technique = 4;
      step.runIndex = ri;
      step.cells = empty;
      step.combinationMask = alive[0];
      std::ostringstream reason;
      reason << "The " << runName(ri) << " has " << masks.size()
             << " ways of adding up, but only " << digitList(alive[0])
             << " fits the digits its cells can still hold, so the empty "
                "cells must hold exactly those digits.";
      step.reason = reason.str();
      return step;
    }

    // A digit no remaining arrangement can place leaves its cell.
    for (int cell : empty) {
      std::vector<int> rest;
      for (int idx : empty) {
        if (idx != cell) rest.push_back(idx);
      }
      std::vector<int> ruled;
      for (int d : maskToDigits(cand_[static_cast<size_t>(cell)])) {
        uint16_t bit = bitFor(d);
        bool survives = false;
        for (uint16_t m : alive) {
          if ((m & bit) == 0) continue;
          if (placeable(rest, static_cast<uint16_t>((m & ~used) & ~bit))) {
            survives = true;
            break;
          }
        }
        if (!survives) ruled.push_back(d);
      }
      if (ruled.empty()) continue;
      LogicStep step;
      step.kind = LogicStepKind::RuledOutDigit;
      step.technique = 4;
      step.runIndex = ri;
      step.cells = {cell};
      step.ruledCells = {cell};
      step.ruledDigits = ruled;
      const std::string desc = cellNameInRun(board_, run, cell);
      std::ostringstream reason;
      reason << "The " << runName(ri) << " has " << masks.size()
             << " ways of adding up and " << alive.size()
             << " of them fit the digits its cells can still hold. None "
                "of those places "
             << digitList(bitsFor(ruled)) << " in " << desc << ", so "
             << desc << " cannot be " << digitList(bitsFor(ruled)) << ".";
      step.reason = reason.str();
      return step;
    }
  }
  return std::nullopt;
}

std::optional<LogicStep> LogicEngine::tryOverlapSumComparison() {
  // Pairs of runs of equal length and equal sum that cross in exactly
  // one cell: the sides must then add up to the same total.
  for (int ai = 0; ai < static_cast<int>(board_.runs().size()); ++ai) {
    const Run& a = board_.runs()[static_cast<size_t>(ai)];
    if (!a.horizontal) continue;
    for (int di = 0; di < static_cast<int>(board_.runs().size()); ++di) {
      const Run& d = board_.runs()[static_cast<size_t>(di)];
      if (d.horizontal) continue;
      if (a.cells.size() != d.cells.size() || a.cells.size() < 2) continue;
      if (a.sum != d.sum) continue;
      int cross = -1;
      int shared = 0;
      for (int idx : a.cells) {
        if (board_.downRunOf(board_.rowOf(idx), board_.colOf(idx)) == di) {
          ++shared;
          cross = idx;
        }
      }
      if (shared != 1) continue;
      // The crossing cell belongs to both runs; describe it via its
      // across run (the pair's message names both, across first).
      const std::string crossDesc = kakuroCellName(board_, cross);

      std::vector<int> sideA;
      std::vector<int> sideD;
      for (int idx : a.cells) {
        if (idx != cross) sideA.push_back(idx);
      }
      for (int idx : d.cells) {
        if (idx != cross) sideD.push_back(idx);
      }
      uint16_t usedA = usedDigits(board_, a);
      uint16_t usedD = usedDigits(board_, d);
      int len = static_cast<int>(sideA.size());

      // Placeable arrangements of one side, grouped by their sum. A
      // one-cell side has single-digit arrangements, which the
      // combinations table does not cover.
      std::vector<std::vector<uint16_t>> bySumA(82);
      std::vector<std::vector<uint16_t>> bySumD(82);
      auto buildSide = [&](const std::vector<int>& side, uint16_t used,
                           std::vector<std::vector<uint16_t>>* out) {
        out->assign(82, {});
        if (len == 1) {
          for (int d = 1; d <= 9; ++d) {
            uint16_t m = bitFor(d);
            if ((m & used) != 0) continue;
            if (!placeable(side, m)) continue;
            (*out)[d].push_back(m);
          }
          return;
        }
        for (int s = minSumFor(len); s <= maxSumFor(len); ++s) {
          for (uint16_t m : combinationsFor(s, len)) {
            if ((m & used) == 0 && placeable(side, m))
              (*out)[s].push_back(m);
          }
        }
      };
      buildSide(sideA, usedA, &bySumA);
      buildSide(sideD, usedD, &bySumD);

      // The crossing cell: digit x needs arrangements on both sides that
      // add up to sum - x and do not repeat x.
      for (int x : maskToDigits(cand_[static_cast<size_t>(cross)])) {
        int s = a.sum - x;
        uint16_t bit = bitFor(x);
        bool ok = s >= minSumFor(len) && s <= maxSumFor(len) &&
                  avoidsDigit(bySumA, s, bit) && avoidsDigit(bySumD, s, bit);
        if (ok) continue;
        LogicStep step;
        step.kind = LogicStepKind::RuledOutDigit;
        step.technique = 5;
        step.runIndex = ai;
        step.cells = {cross};
        step.ruledCells = {cross};
        step.ruledDigits = {x};
        std::ostringstream reason;
        reason << "The " << runName(ai) << " and " << runName(di)
               << " have the same length and sum, and they cross at "
               << crossDesc << ". Whatever " << crossDesc
               << " holds, the other cells on the two sides add up to the "
                  "same total. But " << x << " leaves no fitting arrangement "
                  "on both sides, so " << crossDesc << " cannot be " << x
               << ".";
        step.reason = reason.str();
        return step;
      }

      // Pair the side arrangements with equal sums; a digit-cell that no
      // surviving pair at any sum can place is ruled out.
      for (int which = 0; which < 2; ++which) {
        const std::vector<int>& side = which == 0 ? sideA : sideD;
        const std::vector<std::vector<uint16_t>>& own =
            which == 0 ? bySumA : bySumD;
        const std::vector<std::vector<uint16_t>>& other =
            which == 0 ? bySumD : bySumA;
        for (int cell : side) {
          std::vector<int> rest;
          for (int idx : side) {
            if (idx != cell) rest.push_back(idx);
          }
          std::vector<int> ruled;
          for (int dg : maskToDigits(cand_[static_cast<size_t>(cell)])) {
            bool survives = false;
            for (int s = minSumFor(len); s <= maxSumFor(len) && !survives;
                 ++s) {
              if (own[static_cast<size_t>(s)].empty()) continue;
              if (other[static_cast<size_t>(s)].empty()) continue;
              int x = a.sum - s;
              if (x < 1 || x > 9) continue;
              if ((cand_[static_cast<size_t>(cross)] & bitFor(x)) == 0)
                continue;
              for (uint16_t m : own[static_cast<size_t>(s)]) {
                if ((m & bitFor(dg)) == 0 || (m & bitFor(x)) != 0) continue;
                if (!placeable(rest, static_cast<uint16_t>(m & ~bitFor(dg))))
                  continue;
                if (avoidsDigit(other, s, bitFor(x))) {
                  survives = true;
                  break;
                }
              }
            }
            if (!survives) ruled.push_back(dg);
          }
          if (ruled.empty()) continue;
          LogicStep step;
          step.kind = LogicStepKind::RuledOutDigit;
          step.technique = 5;
          step.runIndex = ai;
          step.cells = {cell};
          step.ruledCells = {cell};
          step.ruledDigits = ruled;
          const std::string cellDesc = cellNameInRun(
              board_, which == 0 ? a : d, cell);
          std::ostringstream reason;
          reason << "The " << runName(ai) << " and " << runName(di)
                 << " have the same length and sum, and they cross at "
                 << crossDesc << ". Whatever " << crossDesc
                 << " holds, the other cells on the two sides add up to the "
                    "same total. No pair of fitting arrangements places "
                 << digitList(bitsFor(ruled)) << " in " << cellDesc << ", so "
                 << cellDesc << " cannot be " << digitList(bitsFor(ruled))
                 << ".";
          step.reason = reason.str();
          return step;
        }
      }
    }
  }
  return std::nullopt;
}

}  // namespace kakuro