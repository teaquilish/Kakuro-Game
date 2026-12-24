#include "core/generator_pattern.h"

#include <algorithm>

#include "core/combinations.h"
#include "core/generator.h"
#include "core/solver.h"

namespace kakuro {
namespace {

// Sums with at most `maxCombos` digit combinations for a run of that
// length: the extreme sums (3, 4, 16, 17 in two cells; 6, 7, 23, 24 in
// three; ...) constrain a run hard, which is what makes a dense puzzle
// solvable by hand instead of by search. Level 0 disables the bias.
const std::vector<int>& allowedSums(int len, int maxCombos) {
  static std::vector<std::vector<std::vector<int>>> table(
      10, std::vector<std::vector<int>>(5));
  static bool built = false;
  if (!built) {
    built = true;
    for (int l = 2; l <= 9; ++l) {
      for (int mc = 1; mc <= 4; ++mc) {
        for (int s = minSumFor(l); s <= maxSumFor(l); ++s) {
          if (combinationsFor(s, l).size() <= static_cast<size_t>(mc))
            table[static_cast<size_t>(l)][static_cast<size_t>(mc)].push_back(s);
        }
      }
    }
  }
  return table[static_cast<size_t>(len)][static_cast<size_t>(maxCombos)];
}

bool sumAllowed(int len, int sum, int maxCombos) {
  const std::vector<int>& ok = allowedSums(len, maxCombos);
  return std::binary_search(ok.begin(), ok.end(), sum);
}

int whiteShareOf(const std::vector<char>& white, int n) {
  int whiteCells = 0;
  int inner = 0;
  for (int r = 1; r < n; ++r) {
    for (int c = 1; c < n; ++c) {
      if (white[static_cast<size_t>(r * n + c)]) ++whiteCells;
      ++inner;
    }
  }
  return inner > 0 ? whiteCells * 100 / inner : 0;
}

// All maximal white runs of any length: rows first, then columns.
std::vector<std::vector<int>> runsOf(const std::vector<char>& white, int n) {
  std::vector<std::vector<int>> runs;
  for (int r = 0; r < n; ++r) {
    int c = 0;
    while (c < n) {
      if (!white[static_cast<size_t>(r * n + c)]) {
        ++c;
        continue;
      }
      int start = c;
      while (c < n && white[static_cast<size_t>(r * n + c)]) ++c;
      std::vector<int> cells;
      for (int x = start; x < c; ++x) cells.push_back(r * n + x);
      runs.push_back(std::move(cells));
    }
  }
  for (int c = 0; c < n; ++c) {
    int r = 0;
    while (r < n) {
      if (!white[static_cast<size_t>(r * n + c)]) {
        ++r;
        continue;
      }
      int start = r;
      while (r < n && white[static_cast<size_t>(r * n + c)]) ++r;
      std::vector<int> cells;
      for (int x = start; x < r; ++x) cells.push_back(x * n + c);
      runs.push_back(std::move(cells));
    }
  }
  return runs;
}

// True when every maximal white run has 2..5 cells.
bool lengthsOk(const std::vector<char>& white, int n) {
  for (const std::vector<int>& run : runsOf(white, n)) {
    int len = static_cast<int>(run.size());
    if (len < 2 || len > 5) return false;
  }
  return true;
}

// True when no run repeats a digit and every sum is achievable for its
// length; the fill then is a genuine solution candidate.
bool fillRunsValid(const std::vector<char>& white,
                   const std::vector<int>& digits, int n) {
  for (const std::vector<int>& run : runsOf(white, n)) {
    uint16_t seen = 0;
    int sum = 0;
    for (int idx : run) {
      int d = digits[static_cast<size_t>(idx)];
      uint16_t bit = static_cast<uint16_t>(1u << (d - 1));
      if (d < 1 || d > 9 || (seen & bit) != 0) return false;
      seen = static_cast<uint16_t>(seen | bit);
      sum += d;
    }
    int len = static_cast<int>(run.size());
    if (sum < minSumFor(len) || sum > maxSumFor(len)) return false;
  }
  return true;
}

bool adjacentToWhite(const std::vector<char>& white, int idx, int n) {
  int r = idx / n;
  int c = idx % n;
  if (r > 0 && white[static_cast<size_t>(idx - n)]) return true;
  if (r < n - 1 && white[static_cast<size_t>(idx + n)]) return true;
  if (c > 0 && white[static_cast<size_t>(idx - 1)]) return true;
  if (c < n - 1 && white[static_cast<size_t>(idx + 1)]) return true;
  return false;
}

// Digits a new cell can take: not used by the white cells around it on
// the old board. Duplicates among several new cells of one run are
// caught later by fillRunsValid.
std::vector<int> freeDigits(const std::vector<char>& white,
                            const std::vector<int>& digits, int idx, int n) {
  int r = idx / n;
  int c = idx % n;
  uint16_t used = 0;
  auto note = [&](int other) {
    int d = digits[static_cast<size_t>(other)];
    if (d > 0) used = static_cast<uint16_t>(used | (1u << (d - 1)));
  };
  for (int x = c - 1; x >= 0 && white[static_cast<size_t>(r * n + x)]; --x)
    note(r * n + x);
  for (int x = c + 1; x < n && white[static_cast<size_t>(r * n + x)]; ++x)
    note(r * n + x);
  for (int y = r - 1; y >= 0 && white[static_cast<size_t>(y * n + c)]; --y)
    note(y * n + c);
  for (int y = r + 1; y < n && white[static_cast<size_t>(y * n + c)]; ++y)
    note(y * n + c);
  std::vector<int> out;
  for (int d = 1; d <= 9; ++d) {
    if ((used & static_cast<uint16_t>(1u << (d - 1))) == 0) out.push_back(d);
  }
  return out;
}

// Builds the clue board from a fill. False when the board is invalid.
bool boardFromFill(const std::vector<char>& white,
                   const std::vector<int>& digits, int n, Board* boardOut,
                   std::string* err) {
  Board board(n, n);
  std::vector<int> across(static_cast<size_t>(n) * n, 0);
  std::vector<int> down(static_cast<size_t>(n) * n, 0);
  for (const std::vector<int>& run : runsOf(white, n)) {
    bool horizontal = run[0] / n == run[1] / n;
    int sum = 0;
    for (int idx : run) sum += digits[static_cast<size_t>(idx)];
    int r = run[0] / n;
    int c = run[0] % n;
    if (horizontal) across[static_cast<size_t>(r * n + c - 1)] = sum;
    else down[static_cast<size_t>((r - 1) * n + c)] = sum;
  }
  for (int i = 0; i < n * n; ++i) {
    int r = i / n;
    int c = i % n;
    Cell& cell = board.cell(r, c);
    if (white[static_cast<size_t>(i)]) cell.kind = CellKind::White;
    else if (across[static_cast<size_t>(i)] || down[static_cast<size_t>(i)])
      cell.kind = CellKind::Clue;
    else cell.kind = CellKind::Black;
    cell.clueAcross = across[static_cast<size_t>(i)];
    cell.clueDown = down[static_cast<size_t>(i)];
  }
  if (!board.buildRuns(err)) return false;
  *boardOut = std::move(board);
  return true;
}

}  // namespace

GrowResult growPuzzle(std::mt19937& rng, int n, int targetShare,
                      int biasLevel, const std::function<bool()>& stopped,
                      Board* boardOut, std::optional<Board>* solutionOut) {
  GrowResult result;
  std::vector<char> white(static_cast<size_t>(n) * n, 0);
  std::vector<int> digits(static_cast<size_t>(n) * n, 0);

  // The seed: the 2x2 block, the smallest unique Kakuro.
  white[static_cast<size_t>(1 * n + 1)] = 1;
  white[static_cast<size_t>(1 * n + 2)] = 1;
  white[static_cast<size_t>(2 * n + 1)] = 1;
  white[static_cast<size_t>(2 * n + 2)] = 1;
  digits[static_cast<size_t>(1 * n + 1)] = 1;
  digits[static_cast<size_t>(1 * n + 2)] = 2;
  digits[static_cast<size_t>(2 * n + 1)] = 3;
  digits[static_cast<size_t>(2 * n + 2)] = 1;
  {
    Board seed;
    std::string seedError;
    if (!boardFromFill(white, digits, n, &seed, &seedError)) {
      result.error = "the seed block is not a valid board: " + seedError;
      return result;
    }
    if (solveBoard(seed, 200000).result != SolveResult::Unique) {
      result.error = "the seed block is not unique";
      return result;
    }
  }

  long long solves = 0;
  constexpr long long kSolveBudget = 4000;
  constexpr long long kNodeCap = 60000;

  // Adds `cells` (all playable and non-white, at least one next to the
  // existing white cells) with fresh digits, keeping every run at 2..5;
  // the first digit combination the solver calls unique wins. False when
  // nothing works or the budget is spent.
  auto tryPlacement = [&](const std::vector<int>& cells, int level,
                          std::vector<char>* whiteOut,
                          std::vector<int>* digitsOut) -> bool {
    std::vector<char> pw = white;
    for (int idx : cells) {
      if (pw[static_cast<size_t>(idx)]) return false;
      pw[static_cast<size_t>(idx)] = 1;
    }
    if (!lengthsOk(pw, n)) return false;
    std::vector<std::vector<int>> choices(cells.size());
    for (size_t k = 0; k < cells.size(); ++k) {
      choices[k] = freeDigits(white, digits, cells[k], n);
      if (choices[k].empty()) return false;
      std::shuffle(choices[k].begin(), choices[k].end(), rng);
      if (choices[k].size() > 2) choices[k].resize(2);
    }
    size_t total = 1;
    for (const std::vector<int>& ch : choices) total *= ch.size();
    for (size_t t = 0; t < total; ++t) {
      if (solves >= kSolveBudget) return false;
      std::vector<int> pd = digits;
      size_t rest = t;
      for (size_t k = 0; k < cells.size(); ++k) {
        pd[static_cast<size_t>(cells[k])] =
            choices[k][rest % choices[k].size()];
        rest /= choices[k].size();
      }
      if (!fillRunsValid(pw, pd, n)) continue;
      if (level > 0) {
        // Every run through a new cell ends at a new cell or is extended
        // by it; prefer sums with few combinations.
        bool biasOk = true;
        for (const std::vector<int>& run : runsOf(pw, n)) {
          bool touches = false;
          for (int idx : run) {
            for (int cell : cells) {
              if (idx == cell) {
                touches = true;
                break;
              }
            }
            if (touches) break;
          }
          if (!touches) continue;
          int sum = 0;
          for (int idx : run) sum += pd[static_cast<size_t>(idx)];
          if (!sumAllowed(static_cast<int>(run.size()), sum, level)) {
            biasOk = false;
            break;
          }
        }
        if (!biasOk) continue;
      }
      Board board;
      std::string err;
      if (!boardFromFill(pw, pd, n, &board, &err)) continue;
      ++solves;
      if (solveBoard(board, kNodeCap).result != SolveResult::Unique) continue;
      *whiteOut = std::move(pw);
      *digitsOut = std::move(pd);
      return true;
    }
    return false;
  };

  // All valid placements next to the existing white cells: singles,
  // dominoes and 2x2 blocks inside the playable area.
  auto collectPlacements = [&]() {
    std::vector<std::vector<int>> placements;
    auto playable = [&](int r, int c) {
      return r >= 1 && r <= n - 1 && c >= 1 && c <= n - 1;
    };
    for (int r = 1; r <= n - 1; ++r) {
      for (int c = 1; c <= n - 1; ++c) {
        int idx = r * n + c;
        if (white[static_cast<size_t>(idx)]) continue;
        bool adj = adjacentToWhite(white, idx, n);
        if (adj) placements.push_back({idx});
        bool right = playable(r, c + 1) && !white[static_cast<size_t>(idx + 1)];
        bool below = playable(r + 1, c) && !white[static_cast<size_t>(idx + n)];
        if (right && (adj || adjacentToWhite(white, idx + 1, n)))
          placements.push_back({idx, idx + 1});
        if (below && (adj || adjacentToWhite(white, idx + n, n)))
          placements.push_back({idx, idx + n});
        if (right && below &&
            !white[static_cast<size_t>(idx + n + 1)]) {
          bool anyAdj = adj || adjacentToWhite(white, idx + 1, n) ||
                        adjacentToWhite(white, idx + n, n) ||
                        adjacentToWhite(white, idx + n + 1, n);
          if (anyAdj)
            placements.push_back({idx, idx + 1, idx + n, idx + n + 1});
        }
      }
    }
    return placements;
  };

  // Main growth: until the share target is met. Biased placements first;
  // when nothing grows, the same placements are tried unbiased.
  while (whiteShareOf(white, n) < targetShare && !stopped() &&
         solves < kSolveBudget) {
    std::vector<std::vector<int>> placements = collectPlacements();
    std::shuffle(placements.begin(), placements.end(), rng);
    bool grew = false;
    for (int level : {biasLevel, 0}) {
      for (const std::vector<int>& cells : placements) {
        if (stopped() || solves >= kSolveBudget) break;
        std::vector<char> pw;
        std::vector<int> pd;
        if (tryPlacement(cells, level, &pw, &pd)) {
          white = std::move(pw);
          digits = std::move(pd);
          grew = true;
          break;
        }
      }
      if (grew) break;
    }
    if (!grew) break;
  }
  result.shareAfterGrow = whiteShareOf(white, n);

  // Border pass: the first and the last playable row and column need at
  // least one white cell. Placements that touch a missing line come
  // first; otherwise the walk extends the blob towards the line.
  auto lineHasWhite = [&](bool row, int index) {
    for (int k = 1; k < n; ++k) {
      int idx = row ? index * n + k : k * n + index;
      if (white[static_cast<size_t>(idx)]) return true;
    }
    return false;
  };
  for (int line = 0; line < 4 && !stopped() && solves < kSolveBudget;
       ++line) {
    bool row = line < 2;
    int index = line % 2 == 0 ? 1 : n - 1;
    if (lineHasWhite(row, index)) continue;
    bool reached = false;
    for (int attempt = 0; attempt < 40 && !reached && !stopped() &&
                          solves < kSolveBudget;
         ++attempt) {
      std::vector<std::vector<int>> placements;
      std::vector<std::vector<int>> approaching;
      for (const std::vector<int>& cells : collectPlacements()) {
        bool touches = false;
        int dist = n;
        for (int idx : cells) {
          int r = idx / n;
          int c = idx % n;
          int d = row ? (index == 1 ? r - 1 : n - 1 - r)
                      : (index == 1 ? c - 1 : n - 1 - c);
          if (d <= 0) touches = true;
          dist = std::min(dist, d);
        }
        if (touches) placements.push_back(cells);
        else approaching.push_back(cells);
      }
      std::vector<std::vector<int>>* pool =
          placements.empty() ? &approaching : &placements;
      if (pool->empty()) break;
      std::shuffle(pool->begin(), pool->end(), rng);
      for (const std::vector<int>& cells : *pool) {
        if (stopped() || solves >= kSolveBudget) break;
        std::vector<char> pw;
        std::vector<int> pd;
        // Biased first: a border run with a generic sum is exactly what
        // makes the logic engine stick later on.
        bool placed = tryPlacement(cells, biasLevel, &pw, &pd) ||
                      tryPlacement(cells, 0, &pw, &pd);
        if (placed) {
          white = std::move(pw);
          digits = std::move(pd);
          if (lineHasWhite(row, index)) reached = true;
          break;
        }
      }
    }
    if (!reached) {
      std::string what = row ? "row" : "column";
      std::string which = index == 1 ? "first" : "last";
      result.error =
          "could not put a white cell in the " + which + " " + what;
      return result;
    }
  }

  result.share = whiteShareOf(white, n);
  result.solves = static_cast<int>(solves);
  if (result.share < 50) {
    result.error = "grew only to " + std::to_string(result.share) +
                   "% white cells";
    return result;
  }
  Board board;
  std::string err;
  if (!boardFromFill(white, digits, n, &board, &err)) {
    result.error = "the grown pattern is not a valid board: " + err;
    return result;
  }
  Board solution = board;
  for (int i = 0; i < n * n; ++i) {
    if (!white[static_cast<size_t>(i)]) continue;
    solution.cell(i / n, i % n).digit = digits[static_cast<size_t>(i)];
  }
  *boardOut = std::move(board);
  if (solutionOut != nullptr) *solutionOut = std::move(solution);
  result.ok = true;
  return result;
}

}  // namespace kakuro