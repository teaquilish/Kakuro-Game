#include "core/generator.h"

#include <algorithm>
#include <chrono>
#include <functional>
#include <random>
#include <string>
#include <unordered_set>
#include <vector>

#include "core/combinations.h"
#include "core/solver.h"

namespace kakuro {
namespace {

using Clock = std::chrono::steady_clock;

int mirrorIdx(int idx, int n) {
  int r = idx / n;
  int c = idx % n;
  return (n - 1 - r) * n + (n - 1 - c);
}

// All maximal white runs of any length: horizontal rows first, then columns.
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

bool connected(const std::vector<char>& white, int n) {
  int total = 0;
  int first = -1;
  for (int i = 0; i < n * n; ++i) {
    if (white[static_cast<size_t>(i)]) {
      ++total;
      if (first < 0) first = i;
    }
  }
  if (total == 0) return false;
  std::vector<char> seen = white;
  std::vector<int> stack{first};
  int reached = 0;
  while (!stack.empty()) {
    int cur = stack.back();
    stack.pop_back();
    if (!seen[static_cast<size_t>(cur)]) continue;
    seen[static_cast<size_t>(cur)] = 0;
    ++reached;
    int r = cur / n;
    int c = cur % n;
    if (r > 0 && white[static_cast<size_t>(cur - n)] && seen[static_cast<size_t>(cur - n)])
      stack.push_back(cur - n);
    if (r < n - 1 && white[static_cast<size_t>(cur + n)] && seen[static_cast<size_t>(cur + n)])
      stack.push_back(cur + n);
    if (c > 0 && white[static_cast<size_t>(cur - 1)] && seen[static_cast<size_t>(cur - 1)])
      stack.push_back(cur - 1);
    if (c < n - 1 && white[static_cast<size_t>(cur + 1)] && seen[static_cast<size_t>(cur + 1)])
      stack.push_back(cur + 1);
  }
  return reached == total;
}

// Blackens single cells and splits long runs, keeping the pattern
// symmetric. Short runs are preferred because long ones rarely give a
// unique solution. Only ever removes white cells, so it always terminates.
void repairPattern(std::vector<char>& white, int n) {
  for (int iter = 0; iter < 80; ++iter) {
    bool changed = false;
    for (const std::vector<int>& run : runsOf(white, n)) {
      int len = static_cast<int>(run.size());
      int target = -1;
      if (len == 1) target = run[0];
      else if (len > 5) target = run[len / 2];
      if (target < 0) continue;
      white[static_cast<size_t>(target)] = 0;
      white[static_cast<size_t>(mirrorIdx(target, n))] = 0;
      changed = true;
    }
    if (!changed) return;
  }
}

// A random symmetric pattern whose runs are 2..9 cells and which is
// connected; false when no attempt in the cap succeeded.
bool makePattern(std::mt19937& rng, int n, std::vector<char>* out) {
  std::uniform_real_distribution<double> coin(0.0, 1.0);
  for (int attempt = 0; attempt < 80; ++attempt) {
    std::vector<char> white(static_cast<size_t>(n) * n, 0);
    for (int r = 1; r < n - 1; ++r) {
      for (int c = 1; c < n - 1; ++c) {
        if (coin(rng) < 0.38) {
          white[static_cast<size_t>(r * n + c)] = 1;
          white[static_cast<size_t>(mirrorIdx(r * n + c, n))] = 1;
        }
      }
    }
    repairPattern(white, n);
    bool lengthsOk = true;
    for (const std::vector<int>& run : runsOf(white, n)) {
      int len = static_cast<int>(run.size());
      if (len < 2 || len > 9) {
        lengthsOk = false;
        break;
      }
    }
    if (lengthsOk && connected(white, n)) {
      *out = std::move(white);
      return true;
    }
  }
  return false;
}

// Randomized backtracking fill: a digit per white cell, never repeated
// inside a run (checked against the already placed neighbours of both runs).
bool fillGrid(const std::vector<char>& white, int n, std::mt19937& rng,
              std::vector<int>* digitsOut) {
  std::vector<int> digits(static_cast<size_t>(n) * n, 0);
  std::vector<int> order;
  for (int i = 0; i < n * n; ++i) {
    if (white[static_cast<size_t>(i)]) order.push_back(i);
  }
  long long nodes = 0;
  constexpr long long kNodeLimit = 50000;

  std::function<bool(size_t)> place = [&](size_t k) -> bool {
    if (k == order.size()) return true;
    if (++nodes > kNodeLimit) return false;
    int idx = order[k];
    int r = idx / n;
    int c = idx % n;
    uint16_t forbidden = 0;
    auto note = [&digits, &forbidden](int other) {
      int d = digits[static_cast<size_t>(other)];
      if (d > 0) forbidden = static_cast<uint16_t>(forbidden | (1u << (d - 1)));
    };
    for (int x = c - 1; x >= 0 && white[static_cast<size_t>(r * n + x)]; --x)
      note(r * n + x);
    for (int x = c + 1; x < n && white[static_cast<size_t>(r * n + x)]; ++x)
      note(r * n + x);
    for (int y = r - 1; y >= 0 && white[static_cast<size_t>(y * n + c)]; --y)
      note(y * n + c);
    for (int y = r + 1; y < n && white[static_cast<size_t>(y * n + c)]; ++y)
      note(y * n + c);

    std::vector<int> cand;
    for (int d = 1; d <= 9; ++d) {
      if ((forbidden & static_cast<uint16_t>(1u << (d - 1))) == 0) cand.push_back(d);
    }
    std::shuffle(cand.begin(), cand.end(), rng);
    for (int d : cand) {
      digits[static_cast<size_t>(idx)] = d;
      if (place(k + 1)) return true;
      digits[static_cast<size_t>(idx)] = 0;
    }
    return false;
  };
  if (!place(0)) return false;
  *digitsOut = std::move(digits);
  return true;
}

// Builds the clue board from a fill: sums of the runs become the clues at
// the cell before each run's head. Returns false if the board is invalid.
bool boardFromFill(const std::vector<char>& white, const std::vector<int>& digits,
                   int n, Board* boardOut, std::string* err) {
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

// True when no run repeats a digit and every sum is achievable for its length.
bool fillRunsValid(const std::vector<char>& white, const std::vector<int>& digits,
                   int n) {
  for (const std::vector<int>& run : runsOf(white, n)) {
    uint16_t seen = 0;
    int sum = 0;
    for (int idx : run) {
      int d = digits[static_cast<size_t>(idx)];
      uint16_t bit = static_cast<uint16_t>(1u << (d - 1));
      if (seen & bit) return false;
      seen = static_cast<uint16_t>(seen | bit);
      sum += d;
    }
    int len = static_cast<int>(run.size());
    if (sum < minSumFor(len) || sum > maxSumFor(len)) return false;
  }
  return true;
}

// Changes one cell of the fill to a digit that keeps every run valid (no
// repeated digit, sum in range). Preferred cells (e.g. where two solutions
// differ) are tried first. When `seen` is given, the resulting board must
// not be one already visited, so the walk cannot ping-pong between known
// boards. Returns false when nothing worked within the try cap.
bool mutateFill(const std::vector<char>& white, std::vector<int>& digits, int n,
                std::mt19937& rng, const std::vector<int>* preferred,
                const std::unordered_set<std::string>* seen) {
  std::vector<int> pool;
  if (preferred != nullptr && !preferred->empty()) pool = *preferred;
  if (pool.empty()) {
    for (int i = 0; i < n * n; ++i) {
      if (white[static_cast<size_t>(i)]) pool.push_back(i);
    }
  }
  std::shuffle(pool.begin(), pool.end(), rng);

  // Candidate (cell, digit) pairs, shuffled so retries vary.
  std::vector<std::pair<int, int>> candidates;
  candidates.reserve(pool.size() * 9);
  for (int idx : pool) {
    for (int d = 1; d <= 9; ++d) {
      if (d != digits[static_cast<size_t>(idx)])
        candidates.emplace_back(idx, d);
    }
  }
  std::shuffle(candidates.begin(), candidates.end(), rng);

  int tries = 0;
  for (const auto& [idx, d] : candidates) {
    if (++tries > 24) break;
    int& slot = digits[static_cast<size_t>(idx)];
    int old = slot;
    slot = d;
    if (!fillRunsValid(white, digits, n)) {
      slot = old;
      continue;
    }
    if (seen != nullptr) {
      Board probe;
      std::string probeError;
      if (!boardFromFill(white, digits, n, &probe, &probeError) ||
          seen->count(boardToText(probe)) != 0) {
        slot = old;
        continue;
      }
    }
    return true;
  }
  return false;
}

// Extracts a solution's digits as a fill vector; false when the solution
// does not differ from the current fill (chasing to it would be a no-op).
bool fillFromSolution(const std::optional<Board>& solution,
                      const std::vector<char>& white,
                      const std::vector<int>& current, int n,
                      std::vector<int>* out) {
  if (!solution.has_value()) return false;
  std::vector<int> fill(static_cast<size_t>(n) * n, 0);
  bool differs = false;
  for (int i = 0; i < n * n; ++i) {
    if (!white[static_cast<size_t>(i)]) continue;
    int d = solution->cells()[static_cast<size_t>(i)].digit;
    fill[static_cast<size_t>(i)] = d;
    if (d != current[static_cast<size_t>(i)]) differs = true;
  }
  if (!differs) return false;
  *out = std::move(fill);
  return true;
}

}  // namespace

GenerateOutcome generatePuzzle(const GenerateOptions& opts,
                               const std::atomic<bool>* cancel) {
  GenerateOutcome outcome;
  if (opts.size < kMinGenSize || opts.size > kMaxGenSize) {
    outcome.error = "size must be between " + std::to_string(kMinGenSize) +
                    " and " + std::to_string(kMaxGenSize);
    return outcome;
  }
  const int n = opts.size;
  std::mt19937 rng(opts.seed);
  const auto t0 = Clock::now();
  auto stopped = [&]() {
    if (cancel != nullptr && cancel->load()) {
      outcome.cancelled = true;
      return true;
    }
    long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                       Clock::now() - t0)
                       .count();
    return ms > opts.timeLimitMs;
  };

  std::vector<char> white;
  if (!makePattern(rng, n, &white)) {
    outcome.error = outcome.cancelled ? "generation cancelled"
                                      : "no valid pattern found in time";
    return outcome;
  }

  std::vector<int> digits;
  for (int refill = 0; refill < 20 && !stopped(); ++refill) {
    if (fillGrid(white, n, rng, &digits)) break;
    digits.clear();
  }
  if (digits.empty()) {
    outcome.error = outcome.cancelled ? "generation cancelled"
                                      : "could not fill the pattern in time";
    return outcome;
  }

  // The time limit is the real cap; the round limit only guards against a
  // pathological loop when timeLimitMs is huge.
  std::unordered_set<std::string> seenBoards;
  for (int round = 0; round < 2000000 && !stopped(); ++round) {
    outcome.attempts = round + 1;
    if (digits.empty() && !fillGrid(white, n, rng, &digits)) continue;
    Board board;
    std::string boardError;
    if (!boardFromFill(white, digits, n, &board, &boardError)) {
      if (!fillGrid(white, n, rng, &digits)) digits.clear();
      continue;
    }
    seenBoards.insert(boardToText(board));
    // Bigger grids get a smaller search cap: proving uniqueness there can
    // otherwise burn seconds on one round.
    SolveOutcome sol = solveBoard(board, n <= 12 ? 1000000 : 200000);
    if (sol.result == SolveResult::Multiple) {
      // Chase: adopt a different solution as the new fill. Its run sums
      // become new clues, so the solution chased away stops fitting. Boards
      // already seen are skipped, so the walk cannot cycle forever.
      std::vector<std::vector<int>> candidates;
      std::vector<int> chase;
      if (fillFromSolution(sol.solution, white, digits, n, &chase))
        candidates.push_back(chase);
      if (fillFromSolution(sol.second, white, digits, n, &chase))
        candidates.push_back(chase);
      std::shuffle(candidates.begin(), candidates.end(), rng);
      bool chased = false;
      for (const std::vector<int>& cand : candidates) {
        Board probe;
        std::string probeError;
        if (!boardFromFill(white, cand, n, &probe, &probeError)) continue;
        if (seenBoards.count(boardToText(probe)) != 0) continue;
        digits = cand;
        chased = true;
        break;
      }
      if (!chased) {
        // Every chase would repeat a board: nudge the fill randomly instead.
        std::vector<int> diff;
        if (sol.solution.has_value() && sol.second.has_value()) {
          for (int i = 0; i < n * n; ++i) {
            if (!white[static_cast<size_t>(i)]) continue;
            if (sol.solution->cells()[static_cast<size_t>(i)].digit !=
                sol.second->cells()[static_cast<size_t>(i)].digit)
              diff.push_back(i);
          }
        }
        if (!mutateFill(white, digits, n, rng,
                        diff.empty() ? nullptr : &diff, &seenBoards) &&
            !fillGrid(white, n, rng, &digits)) {
          digits.clear();
        }
      }
      continue;
    }
    if (sol.result != SolveResult::Unique || !sol.solution.has_value()) {
      // Search limit or an unexpected dead end: start the fill over.
      if (!fillGrid(white, n, rng, &digits)) digits.clear();
      continue;
    }
    PuzzleAnalysis analysis = analyzePuzzle(board);
    if (analysis.difficulty == opts.target) {
      outcome.ok = true;
      outcome.puzzle = board;
      outcome.solution = sol.solution;
      outcome.analysis = analysis;
      return outcome;
    }
    // Unique, but not the wanted difficulty: nudge the fill and retry.
    if (!mutateFill(white, digits, n, rng, nullptr, &seenBoards)) {
      if (!fillGrid(white, n, rng, &digits)) digits.clear();
    }
  }
  outcome.error = outcome.cancelled
                      ? "generation cancelled"
                      : "no puzzle of the wanted difficulty in time";
  return outcome;
}

}  // namespace kakuro
