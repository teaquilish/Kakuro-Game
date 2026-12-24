// Techniques 4 and 5 of the logic engine, kept in their own file so
// logic.cpp stays small. Both only ever rule digits out (or force the
// last arrangement of a run); the cheap techniques 1-3 keep firing on
// the narrowed candidates afterwards.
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
      reason << "The " << runName(ri) << " run of " << run.cells.size()
             << " cells has " << masks.size()
             << " ways of adding up, but only " << digitList(alive[0])
             << " fits the digits its cells can still hold, so the empty "
                "cells can only hold those digits.";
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
      std::ostringstream reason;
      reason << "The " << runName(ri) << " run of " << run.cells.size()
             << " cells has " << masks.size() << " ways of adding up and "
             << alive.size() << " of them fit the digits its cells can "
                "still hold. None of those places "
             << digitList(bitsFor(ruled)) << " in " << cellName(cell)
             << ", so " << cellName(cell) << " cannot be "
             << digitList(bitsFor(ruled)) << ".";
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
               << " runs have the same length and sum and cross in "
               << cellName(cross) << "; whatever " << cellName(cross)
               << " holds, the other cells of both runs add up to the same "
                  "total. But " << x << " leaves no fitting arrangement on "
               << "both sides, so " << cellName(cross) << " cannot be " << x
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
            std::ostringstream reason;
            reason << "The " << runName(ai) << " and " << runName(di)
                   << " runs have the same length and sum and cross in "
                   << cellName(cross) << "; whatever " << cellName(cross)
                   << " holds, the other cells of both runs add up to the "
                      "same total. No pair of fitting arrangements places "
                   << digitList(bitsFor(ruled)) << " in " << cellName(cell)
                   << ", so " << cellName(cell) << " cannot be "
                   << digitList(bitsFor(ruled)) << ".";
            step.reason = reason.str();
            return step;
          }
        }
    }
  }
  return std::nullopt;
}

}  // namespace kakuro