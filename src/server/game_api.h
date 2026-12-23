#pragma once
// The game's request endpoints (see the table in DESIGN.md): puzzle list,
// load, digit entry, notes, undo/redo, restart, hint, position check,
// solve, automatic notes. Generation endpoints arrive in phase 7.
//
// All state lives in one core GameState guarded by one mutex, so requests
// from different connections are serialized. The timer is driven by the
// deltas between requests (DESIGN.md): it survives page refreshes and
// pauses while no request comes in.

#include <chrono>
#include <mutex>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "core/gamestate.h"
#include "server/http.h"
#include "server/json.h"

namespace kakuro {

struct PuzzleInfo {
  std::string id;         // e.g. "easy/welcome.kakuro"
  std::string difficulty; // "easy" | "medium" | "hard"
  std::string path;       // filesystem path of the puzzle file
};

class GameApi {
 public:
  explicit GameApi(std::string puzzlesDir);

  // Handles one request whose target starts with /api/. Never throws:
  // bad input produces a clear JSON error.
  HttpResponse handle(const HttpRequest& req);

  // Number of bundled puzzles found at construction (used by tests).
  size_t librarySize() const;

  // The data the page embeds at startup: {"state": ..., "puzzles": [...]},
  // so the first paint already shows the grid and the puzzle menu.
  std::string pageData() const;

 private:
  HttpResponse handleState();
  HttpResponse handlePuzzles();
  HttpResponse handleLoad(const json::Value& body);
  HttpResponse handleNew(const json::Value& body);
  HttpResponse handleDigit(const json::Value& body);
  HttpResponse handleNotes(const json::Value& body);
  HttpResponse handleAutoNotes(const json::Value& body);
  HttpResponse handleUndo();
  HttpResponse handleRedo();
  HttpResponse handleRestart();
  HttpResponse handleHint(const json::Value& body);
  HttpResponse handleCheck(const json::Value& body);
  HttpResponse handleSolve(const json::Value& body);

  // Loads a bundled puzzle by id into the game. Returns an error response
  // when the id is unknown or the file is broken.
  HttpResponse loadById(const std::string& id);

  // Full game state as JSON (null when no game is loaded).
  json::Value stateValue() const;
  json::Value puzzleListValue() const;
  // {"ok": true, "state": ...} with the current state.
  HttpResponse stateResponse() const;
  // Advances the timer by the time since the previous request.
  void tickLocked();

  void scanLibrary();

  std::string puzzlesDir_;
  std::vector<PuzzleInfo> library_;  // sorted, built once at construction
  std::mt19937 rng_;

  mutable std::mutex mu_;  // guards the game and library, reads included
  std::optional<GameState> game_;
  std::string currentId_;
  std::string currentDifficulty_;
  std::chrono::steady_clock::time_point lastTick_;
};

}  // namespace kakuro
