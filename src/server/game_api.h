#pragma once
// The game's request endpoints (see the table in DESIGN.md): puzzle list,
// load, digit entry, notes, undo/redo, restart, hint, position check,
// solve, automatic notes and puzzle generation.
//
// All state lives in one core GameState guarded by one mutex, so requests
// from different connections are serialized. The timer is driven by the
// deltas between requests (DESIGN.md): it survives page refreshes and
// pauses while no request comes in.
//
// Generation runs on its own thread (one job at a time) so no request ever
// blocks on it; the page polls /api/generate/status for progress and can
// cancel. A finished puzzle becomes the current game right away.

#include <atomic>
#include <chrono>
#include <mutex>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "core/gamestate.h"
#include "core/generator.h"
#include "server/http.h"
#include "server/json.h"

namespace kakuro {

struct PuzzleInfo {
  std::string id;         // e.g. "easy/welcome.kakuro"
  std::string difficulty; // "easy" | "medium" | "hard"
  std::string path;       // filesystem path of the puzzle file
};

// The one generation job slot.
struct GenJob {
  // "idle" (nothing yet), "running", "done", "failed", "cancelled".
  std::string phase = "idle";
  unsigned long long id = 0;
  int size = 0;
  std::string difficulty;
  unsigned long long seedsTried = 0;  // progress: seeds consumed
  long long attempts = 0;             // progress: generator rounds
  std::string error;
};

class GameApi {
 public:
  // savePath: when non-empty, the in-progress game is written to this
  // file after every change and restored on startup (autosave).
  explicit GameApi(std::string puzzlesDir, std::string savePath = "");
  ~GameApi();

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
  HttpResponse handlePause(const json::Value& body);
  // Item 6: the assist setting and Try mode. Both are settings, so both
  // survive loading another puzzle; the save file carries them too.
  HttpResponse handleAssist(const json::Value& body);
  HttpResponse handleTry(const json::Value& body);
  HttpResponse handleKeep();
  HttpResponse handleDiscard();
  // Item 7: import a puzzle from pasted text. Without "load" the call is
  // a check: it parses and counts the solutions (stopping at two).
  HttpResponse handleImport(const json::Value& body);
  HttpResponse dispatchLocked(const HttpRequest& req);  // mu_ held
  HttpResponse handleGenerate(const json::Value& body);
  HttpResponse handleGenerateCancel(const json::Value& body);
  HttpResponse handleGenerateStatus();
  // Runs on the job thread: tries seeds inside the deadline until the
  // puzzle is found, cancelled or the time runs out.
  void runGenerateJob(unsigned long long id, int size, DifficultyLevel target,
                      unsigned int seed, long long timeLimitMs);
  json::Value genJobValue() const;
  void restoreSavedGame();  // constructor only; mu_ held or not yet shared
  void persistLocked() const;  // mu_ held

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
  std::string savePath_;
  std::chrono::steady_clock::time_point lastTick_;
  bool paused_ = false;  // set by the page when the tab is hidden
  // The two play settings (item 6), remembered between games. A restored
  // save adopts them; a freshly loaded puzzle gets them applied.
  AssistMode assistMode_ = AssistMode::Classic;
  bool trySetting_ = false;

  // Generation: one job at a time. genMu_ guards gen_; the worker never
  // holds both mutexes at once, so no lock order can deadlock.
  mutable std::mutex genMu_;
  GenJob gen_;
  std::atomic<bool> genCancel_{false};
  std::thread genWorker_;
  unsigned long long nextGenId_ = 1;
};

}  // namespace kakuro
