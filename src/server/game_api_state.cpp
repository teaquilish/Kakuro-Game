#include "server/game_api.h"

#include "core/board.h"
#include "core/combinations.h"
#include "core/rules.h"
#include "server/api_support.h"

namespace kakuro {
namespace {

const char* kindName(CellKind kind) {
  switch (kind) {
    case CellKind::Black: return "black";
    case CellKind::Clue: return "clue";
    case CellKind::White: return "white";
  }
  return "black";
}

const char* statusName(RunStatus status) {
  switch (status) {
    case RunStatus::Empty: return "empty";
    case RunStatus::Partial: return "partial";
    case RunStatus::Complete: return "complete";
    case RunStatus::Duplicate: return "duplicate";
    case RunStatus::SumTooLarge: return "sumTooLarge";
    case RunStatus::WrongSum: return "wrongSum";
  }
  return "empty";
}

}  // namespace

// The JSON serialization of the whole game: every cell, every run with
// its status, all combinations for the clue and the ones that still fit
// the digits entered so far. The page only renders what comes from here;
// it never computes combinations or statuses itself.

json::Value GameApi::stateValue() const {
  if (!game_.has_value()) return json::Value{};  // null
  const GameState& gs = *game_;
  const Board& board = gs.board();

  json::Value s = json::Value::makeObject();
  s.set("rows", num(board.rows()));
  s.set("cols", num(board.cols()));

  json::Value cells = json::Value::makeArray();
  const std::vector<uint8_t>& helper = gs.helperFlags();
  const std::vector<uint8_t>& tryFlags = gs.tryFlags();
  for (size_t i = 0; i < board.cells().size(); ++i) {
    const Cell& c = board.cells()[i];
    json::Value v = json::Value::makeObject();
    v.set("kind", str(kindName(c.kind)));
    v.set("clueDown", num(c.clueDown));
    v.set("clueAcross", num(c.clueAcross));
    v.set("digit", num(c.digit));
    v.set("notes", num(c.notes));
    // 1 when a helper (hint, solve, step, Lazy) filled this digit; the
    // page tints those differently from the player's own.
    v.set("helper", num(helper[i]));
    // 1 when this digit is a Try-mode guess: it looks different and
    // Keep/Discard decide its fate.
    v.set("try", num(tryFlags[i]));
    cells.push(v);
  }
  s.set("cells", cells);

  std::vector<RunStatus> statuses = allRunStatuses(board);
  json::Value runs = json::Value::makeArray();
  for (size_t i = 0; i < board.runs().size(); ++i) {
    const Run& run = board.runs()[i];
    json::Value v = json::Value::makeObject();
    v.set("sum", num(run.sum));
    v.set("horizontal", yes(run.horizontal));
    v.set("clueRow", num(run.clueRow));
    v.set("clueCol", num(run.clueCol));
    v.set("cells", intArray(run.cells));
    v.set("status", str(statusName(statuses[i])));
    if (runStatusIsBad(statuses[i])) {
      // "Why is this red?" — the rules engine explains it here, once.
      v.set("reason", str(runExplanation(board, run, statuses[i])));
    }
    uint16_t used = 0;
    for (int idx : run.cells) {
      int d = board.cells()[static_cast<size_t>(idx)].digit;
      if (d > 0) used = static_cast<uint16_t>(used | (1u << (d - 1)));
    }
    json::Value combos = json::Value::makeArray();
    json::Value fits = json::Value::makeArray();
    for (uint16_t mask :
         combinationsFor(run.sum, static_cast<int>(run.cells.size()))) {
      combos.push(intArray(maskToDigits(mask)));
      if ((mask & used) == used) fits.push(intArray(maskToDigits(mask)));
    }
    v.set("combos", combos);
    v.set("fits", fits);
    runs.push(v);
  }
  s.set("runs", runs);

  s.set("flagged", intArray(flaggedCells(board)));
  s.set("paused", yes(paused_));
  s.set("timerMs", num(static_cast<double>(gs.elapsedMs())));
  s.set("won", yes(gs.won()));
  s.set("winTimeMs", num(static_cast<double>(gs.winTimeMs())));
  s.set("revealed", yes(gs.revealed()));
  s.set("mistakes", num(static_cast<double>(gs.mistakes())));
  s.set("hintsUsed", num(static_cast<double>(gs.hintsUsed())));
  s.set("canUndo", yes(gs.canUndo()));
  s.set("canRedo", yes(gs.canRedo()));
  s.set("moveCount", num(static_cast<double>(gs.moveCount())));
  // Item 6: the play settings and the Lazy win note.
  s.set("assist", str(assistModeName(gs.assistMode())));
  s.set("tryMode", yes(gs.tryMode()));
  s.set("winUsedLazy", yes(gs.winUsedLazy()));

  json::Value puzzle = json::Value::makeObject();
  puzzle.set("id", str(currentId_));
  puzzle.set("difficulty", str(currentDifficulty_));
  s.set("puzzle", puzzle);
  return s;
}

}  // namespace kakuro
