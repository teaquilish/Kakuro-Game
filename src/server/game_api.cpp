#include "server/game_api.h"

#include <algorithm>
#include <filesystem>
#include <fstream>

#include "core/board.h"
#include "core/helpers.h"
#include "core/parser.h"
#include "core/rules.h"
#include "core/solver.h"
#include "server/api_support.h"

namespace kakuro {
namespace {

// --- small helpers local to this file ---------------------------------------

// A "nothing to do" answer that still carries the current state, so the
// page never needs a second request.
json::Value errorJsonWithState(const std::string& message,
                               const json::Value& state) {
  json::Value v = errorJson(message);
  v.set("state", state);
  return v;
}

// Endpoints that take a POST body. Unknown paths must answer 404 before
// the method check, so that "GET /api/nothing" is a 404, not a 405.
bool isPostEndpoint(const std::string& path) {
  return path == "/api/load" || path == "/api/new" || path == "/api/digit" ||
         path == "/api/notes" || path == "/api/notes/auto" ||
         path == "/api/undo" || path == "/api/redo" ||
         path == "/api/restart" || path == "/api/hint" ||
         path == "/api/check" || path == "/api/solve" ||
         path == "/api/pause" || path == "/api/assist" ||
         path == "/api/try" || path == "/api/keep" ||
         path == "/api/discard" || path == "/api/import";
}

}  // namespace

GameApi::GameApi(std::string puzzlesDir, std::string savePath)
    : puzzlesDir_(std::move(puzzlesDir)),
      rng_(std::random_device{}()),
      savePath_(std::move(savePath)),
      lastTick_(std::chrono::steady_clock::now()) {
  scanLibrary();
  restoreSavedGame();
}

// Brings back the autosaved game, if there is a readable one. A broken
// save file is ignored: a fresh start is better than a crash.
void GameApi::restoreSavedGame() {
  if (savePath_.empty()) return;
  std::ifstream in(savePath_, std::ios::binary);
  if (!in) return;
  std::string data((std::istreambuf_iterator<char>(in)),
                   std::istreambuf_iterator<char>());
  std::string err;
  auto gs = GameState::deserialize(data, &err);
  if (!gs.has_value()) return;
  // The save carries the two play settings; adopt them so a restart of
  // the program keeps the way the player likes to play.
  assistMode_ = gs->assistMode();
  trySetting_ = gs->tryMode();
  game_ = std::move(*gs);
  currentId_ = "saved";
  currentDifficulty_ = "";
}

void GameApi::persistLocked() const {
  if (savePath_.empty() || !game_.has_value()) return;
  std::ofstream out(savePath_, std::ios::binary);
  if (out) out << game_->serialize();
}

GameApi::~GameApi() {
  genCancel_.store(true);
  if (genWorker_.joinable()) genWorker_.join();
}

void GameApi::scanLibrary() {
  library_.clear();
  namespace fs = std::filesystem;
  std::error_code ec;
  for (const char* difficulty : {"easy", "medium", "hard"}) {
    fs::path dir = fs::path(puzzlesDir_) / difficulty;
    if (!fs::is_directory(dir, ec)) continue;
    std::vector<fs::path> files;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
      if (ec) break;
      if (!entry.is_regular_file()) continue;
      if (entry.path().extension() != ".kakuro") continue;
      files.push_back(entry.path());
    }
    std::sort(files.begin(), files.end());
    for (const fs::path& file : files) {
      PuzzleInfo info;
      info.difficulty = difficulty;
      info.id = std::string(difficulty) + "/" + file.filename().string();
      info.path = file.string();
      library_.push_back(std::move(info));
    }
  }
}

size_t GameApi::librarySize() const { return library_.size(); }

std::string GameApi::pageData() const {
  std::lock_guard<std::mutex> lock(mu_);
  json::Value v = json::Value::makeObject();
  v.set("state", stateValue());
  v.set("puzzles", puzzleListValue());
  // The largest grid that still delivers each difficulty, so the page
  // can offer only sizes the generator can actually reach (item 4).
  json::Value feasible = json::Value::makeObject();
  for (DifficultyLevel d : {DifficultyLevel::Easy, DifficultyLevel::Medium,
                            DifficultyLevel::Hard}) {
    feasible.set(difficultyName(d), num(maxFeasibleSize(d)));
  }
  v.set("feasibleMax", feasible);
  // The two play settings (item 6), so the settings window shows the
  // right state on the first paint even before any state arrives.
  v.set("assist", str(assistModeName(assistMode_)));
  v.set("tryMode", yes(trySetting_));
  // The running generation job (if any) rides along, so a page reload
  // shows the progress bar on the first paint instead of after a fetch.
  v.set("gen", genJobValue());
  return json::serialize(v);
}

json::Value GameApi::puzzleListValue() const {
  json::Value list = json::Value::makeArray();
  for (const PuzzleInfo& info : library_) {
    json::Value p = json::Value::makeObject();
    p.set("id", str(info.id));
    p.set("difficulty", str(info.difficulty));
    list.push(p);
  }
  return list;
}

void GameApi::tickLocked() {
  auto now = std::chrono::steady_clock::now();
  long long delta =
      std::chrono::duration_cast<std::chrono::milliseconds>(now - lastTick_)
          .count();
  lastTick_ = now;
  // A single delta never bills more than a few seconds: machine sleep
  // must not count as play time.
  if (delta > 5000) delta = 5000;
  // The timer does not run while the puzzle is won, nor while the page
  // asked for a pause (tab hidden).
  if (game_.has_value() && delta > 0 && !game_->won() && !paused_) {
    game_->addElapsedMs(delta);
  }
}

HttpResponse GameApi::handle(const HttpRequest& req) {
  std::lock_guard<std::mutex> lock(mu_);
  tickLocked();
  HttpResponse res = dispatchLocked(req);
  // Autosave: every successful change is on disk right away, so a
  // restart never loses the game in progress.
  if (req.method == "POST" && res.status == 200) persistLocked();
  return res;
}

HttpResponse GameApi::dispatchLocked(const HttpRequest& req) {
  const std::string& path = req.target;

  if (path == "/api/state") {
    if (req.method != "GET") {
      return jsonReply(405, errorJson("use GET /api/state"));
    }
    return handleState();
  }
  if (path == "/api/puzzles") {
    if (req.method != "GET") {
      return jsonReply(405, errorJson("use GET /api/puzzles"));
    }
    return handlePuzzles();
  }
  // Generation endpoints: one job at a time, cancellable, never blocking.
  if (path == "/api/generate/status") {
    if (req.method != "GET") {
      return jsonReply(405, errorJson("use GET /api/generate/status"));
    }
    return handleGenerateStatus();
  }
  if (path == "/api/generate" || path == "/api/generate/cancel") {
    if (req.method != "POST") {
      return jsonReply(405, errorJson("use POST " + path));
    }
    json::Value body = json::Value::makeObject();
    if (!req.body.empty()) {
      std::string err;
      json::Value parsed;
      if (!json::parse(req.body, &parsed, &err)) {
        return jsonReply(400, errorJson("invalid JSON body: " + err));
      }
      if (parsed.type != json::Type::Object) {
        return jsonReply(400, errorJson("body must be a JSON object"));
      }
      body = std::move(parsed);
    }
    if (path == "/api/generate") return handleGenerate(body);
    return handleGenerateCancel(body);
  }

  if (!isPostEndpoint(path)) {
    return jsonReply(404, errorJson("unknown endpoint"));
  }
  if (req.method != "POST") {
    return jsonReply(405, errorJson("use POST " + path));
  }

  // Every other endpoint takes a JSON object body. An empty body is
  // allowed (undo/redo/restart need no parameters).
  json::Value body = json::Value::makeObject();
  if (!req.body.empty()) {
    std::string err;
    json::Value parsed;
    if (!json::parse(req.body, &parsed, &err)) {
      return jsonReply(400, errorJson("invalid JSON body: " + err));
    }
    if (parsed.type != json::Type::Object) {
      return jsonReply(400, errorJson("body must be a JSON object"));
    }
    body = std::move(parsed);
  }

  if (path == "/api/load") return handleLoad(body);
  if (path == "/api/new") return handleNew(body);
  if (path == "/api/digit") return handleDigit(body);
  if (path == "/api/notes/auto") return handleAutoNotes(body);
  if (path == "/api/notes") return handleNotes(body);
  if (path == "/api/undo") return handleUndo();
  if (path == "/api/redo") return handleRedo();
  if (path == "/api/restart") return handleRestart();
  if (path == "/api/hint") return handleHint(body);
  if (path == "/api/check") return handleCheck(body);
  if (path == "/api/solve") return handleSolve(body);
  if (path == "/api/pause") return handlePause(body);
  if (path == "/api/assist") return handleAssist(body);
  if (path == "/api/try") return handleTry(body);
  if (path == "/api/keep") return handleKeep();
  if (path == "/api/discard") return handleDiscard();
  if (path == "/api/import") return handleImport(body);
  return jsonReply(404, errorJson("unknown endpoint"));
}

HttpResponse GameApi::handleState() { return stateResponse(); }

HttpResponse GameApi::handlePuzzles() {
  json::Value out = json::Value::makeObject();
  out.set("ok", yes(true));
  out.set("puzzles", puzzleListValue());
  return jsonReply(200, out);
}

HttpResponse GameApi::loadById(const std::string& id) {
  for (const PuzzleInfo& info : library_) {
    if (info.id != id) continue;
    std::string parseError;
    auto board = parsePuzzleFile(info.path, &parseError);
    if (!board.has_value()) {
      return jsonReply(500, errorJson("puzzle " + info.id +
                                      " is broken: " + parseError));
    }
    game_ = GameState(std::move(*board));
    // The play settings survive the change of puzzle (item 6).
    game_->setAssistMode(assistMode_);
    game_->setTryMode(trySetting_);
    currentId_ = info.id;
    currentDifficulty_ = info.difficulty;
    return stateResponse();
  }
  return jsonReply(404, errorJson("unknown puzzle id: " + id));
}

HttpResponse GameApi::handleLoad(const json::Value& body) {
  const json::Value* id = body.find("id");
  if (id == nullptr || id->type != json::Type::String) {
    return jsonReply(400, errorJson("missing field \"id\""));
  }
  return loadById(id->asString());
}

HttpResponse GameApi::handleNew(const json::Value& body) {
  const json::Value* difficulty = body.find("difficulty");
  if (difficulty == nullptr || difficulty->type != json::Type::String) {
    return jsonReply(400, errorJson("missing field \"difficulty\""));
  }
  const std::string want = difficulty->asString();
  if (!isDifficulty(want)) {
    return jsonReply(400, errorJson("difficulty must be easy, medium or hard"));
  }
  std::vector<const PuzzleInfo*> matches;
  for (const PuzzleInfo& info : library_) {
    if (info.difficulty == want) matches.push_back(&info);
  }
  if (matches.empty()) {
    return jsonReply(404, errorJson("no puzzles bundled for " + want + " yet"));
  }
  std::uniform_int_distribution<size_t> pick(0, matches.size() - 1);
  return loadById(matches[pick(rng_)]->id);
}

// The /api/generate* endpoints live in game_api_generate.cpp.

HttpResponse GameApi::handleDigit(const json::Value& body) {
  if (!game_.has_value()) {
    return jsonReply(404, errorJson("no puzzle loaded"));
  }
  int row = 0, col = 0, digit = 0;
  std::string err;
  if (!getIntField(body, "row", &row, &err) ||
      !getIntField(body, "col", &col, &err) ||
      !getIntField(body, "digit", &digit, &err)) {
    return jsonReply(400, errorJson(err));
  }
  const Board& board = game_->board();
  if (!board.inBounds(row, col)) {
    return jsonReply(400, errorJson("cell (" + std::to_string(row) + ", " +
                                    std::to_string(col) +
                                    ") is out of range"));
  }
  if (board.cell(row, col).kind != CellKind::White) {
    return jsonReply(400,
                     errorJson("cell (" + std::to_string(row) + ", " +
                               std::to_string(col) + ") is not playable"));
  }
  if (digit < 0 || digit > 9) {
    return jsonReply(400, errorJson("digit must be 0 (clear) or 1..9"));
  }
  const int idx = row * board.cols() + col;
  if (game_->tryMode()) {
    // Try mode: a typed digit is a guess, not a committed move. It does
    // not count as a mistake and triggers no assist; Erase (0) drops the
    // guess on that cell, or clears a committed digit when there is none.
    if (digit == 0) {
      if (game_->tryFlags()[static_cast<size_t>(idx)] != 0) {
        game_->clearGuessAt(row, col);
      } else {
        game_->setDigit(row, col, 0);
      }
    } else if (!game_->setTryDigit(row, col, digit)) {
      return jsonReply(400, errorJson("could not change that cell"));
    }
    json::Value out = json::Value::makeObject();
    out.set("ok", yes(true));
    out.set("state", stateValue());
    return jsonReply(200, out);
  }
  if (!game_->setDigit(row, col, digit)) {
    // False only when nothing would change; that is a harmless no-op.
    const Cell& cell = board.cell(row, col);
    if (cell.digit != digit || cell.notes != 0) {
      return jsonReply(400, errorJson("could not change that cell"));
    }
  }
  if (digit > 0) {
    // A digit entry that turns any of its runs red counts as a mistake.
    for (const Run& run : board.runs()) {
      const bool inRun =
          std::find(run.cells.begin(), run.cells.end(), idx) != run.cells.end();
      if (inRun && runStatusIsBad(runStatus(board, run))) {
        game_->recordMistake();
        break;
      }
    }
  }
  // filledCells: the cells that received a new digit in this move, in
  // move order — the player's cell first, then any Lazy batch. The page
  // staggers the helper fills with it.
  json::Value out = json::Value::makeObject();
  out.set("ok", yes(true));
  out.set("filledCells", intArray(game_->lastFilledCells()));
  out.set("state", stateValue());
  return jsonReply(200, out);
}

HttpResponse GameApi::handleNotes(const json::Value& body) {
  if (!game_.has_value()) {
    return jsonReply(404, errorJson("no puzzle loaded"));
  }
  int row = 0, col = 0;
  std::string err;
  if (!getIntField(body, "row", &row, &err) ||
      !getIntField(body, "col", &col, &err)) {
    return jsonReply(400, errorJson(err));
  }
  const Board& board = game_->board();
  if (!board.inBounds(row, col) || board.cell(row, col).kind != CellKind::White) {
    return jsonReply(400, errorJson("cell (" + std::to_string(row) + ", " +
                                    std::to_string(col) +
                                    ") is not playable"));
  }
  const json::Value* clear = body.find("clearNotes");
  if (clear != nullptr && clear->type == json::Type::Bool && clear->asBool()) {
    game_->clearNotes(row, col);  // false just means: already empty
    return stateResponse();
  }
  int digit = 0;
  if (!getIntField(body, "digit", &digit, &err)) {
    return jsonReply(400, errorJson(err));
  }
  if (digit < 1 || digit > 9) {
    return jsonReply(400, errorJson("note digit must be 1..9"));
  }
  if (!game_->toggleNote(row, col, digit)) {
    return jsonReply(400, errorJson("pencil notes only go on empty cells"));
  }
  return stateResponse();
}

HttpResponse GameApi::handleAutoNotes(const json::Value& body) {
  if (!game_.has_value()) {
    return jsonReply(404, errorJson("no puzzle loaded"));
  }
  bool overwrite = false;
  const json::Value* ow = body.find("overwrite");
  if (ow != nullptr) {
    if (ow->type != json::Type::Bool) {
      return jsonReply(400, errorJson("overwrite must be true or false"));
    }
    overwrite = ow->asBool();
  }
  AutoNotesResult result = autoNotes(*game_, overwrite);
  json::Value out = json::Value::makeObject();
  out.set("ok", yes(result.ok));
  if (!result.ok) {
    out.set("error", str(result.error));
  }
  out.set("filledCells", intArray(result.filledCells));
  out.set("wouldOverwrite", yes(result.wouldOverwrite));
  out.set("overwriteCells", intArray(result.overwriteCells));
  out.set("state", stateValue());
  return jsonReply(200, out);
}

HttpResponse GameApi::handleUndo() {
  if (!game_.has_value()) {
    return jsonReply(404, errorJson("no puzzle loaded"));
  }
  if (!game_->canUndo()) {
    return jsonReply(200, errorJsonWithState("nothing to undo", stateValue()));
  }
  game_->undo();
  return stateResponse();
}

HttpResponse GameApi::handleRedo() {
  if (!game_.has_value()) {
    return jsonReply(404, errorJson("no puzzle loaded"));
  }
  if (!game_->canRedo()) {
    return jsonReply(200, errorJsonWithState("nothing to redo", stateValue()));
  }
  game_->redo();
  return stateResponse();
}

HttpResponse GameApi::handleRestart() {
  if (!game_.has_value()) {
    return jsonReply(404, errorJson("no puzzle loaded"));
  }
  game_->restart();
  return stateResponse();
}

HttpResponse GameApi::handleHint(const json::Value& body) {
  if (!game_.has_value()) {
    return jsonReply(404, errorJson("no puzzle loaded"));
  }
  if (game_->hasGuesses()) {
    // A hint fill is a committed digit; guesses must be resolved first
    // so "Discard restores the board exactly" stays true.
    return jsonReply(400, errorJsonWithState(
        "Keep or discard your guesses first (Try mode).", stateValue()));
  }
  int level = 0;
  std::string err;
  if (!getIntField(body, "level", &level, &err)) {
    return jsonReply(400, errorJson(err));
  }
  if (level < 1 || level > 3) {
    return jsonReply(400, errorJson("hint level must be 1, 2 or 3"));
  }
  HintResult hint = giveHint(*game_, level);
  // Counted as used whenever the hint said something, including the
  // "there is a mistake on the board" answer (ok stays false there).
  if (hint.ok || !hint.message.empty()) game_->recordHint();
  json::Value out = json::Value::makeObject();
  out.set("ok", yes(hint.ok));
  out.set("message", str(hint.message));
  out.set("cells", intArray(hint.cells));
  out.set("fillCell", num(hint.fillCell));
  out.set("fillDigit", num(hint.fillDigit));
  out.set("state", stateValue());
  return jsonReply(200, out);
}

HttpResponse GameApi::handleCheck(const json::Value& body) {
  if (!game_.has_value()) {
    return jsonReply(404, errorJson("no puzzle loaded"));
  }
  int level = 1;
  std::string err;
  if (!getIntField(body, "level", &level, &err)) {
    return jsonReply(400, errorJson(err));
  }
  if (level < 1 || level > 3) {
    return jsonReply(400, errorJson("check level must be 1, 2 or 3"));
  }
  PositionCheckResult check = checkPosition(*game_, level);
  const char* verdict = "uncertain";
  switch (check.verdict) {
    case PositionVerdict::Solvable: verdict = "solvable"; break;
    case PositionVerdict::DeadEnd: verdict = "deadEnd"; break;
    case PositionVerdict::Uncertain: verdict = "uncertain"; break;
  }
  json::Value out = json::Value::makeObject();
  out.set("ok", yes(true));
  out.set("verdict", str(verdict));
  out.set("message", str(check.message));
  out.set("areaCells", intArray(check.areaCells));
  out.set("wrongCells", intArray(check.wrongCells));
  out.set("state", stateValue());
  return jsonReply(200, out);
}

HttpResponse GameApi::handleSolve(const json::Value& body) {
  if (!game_.has_value()) {
    return jsonReply(404, errorJson("no puzzle loaded"));
  }
  if (game_->hasGuesses()) {
    return jsonReply(400, errorJsonWithState(
        "Keep or discard your guesses first (Try mode).", stateValue()));
  }
  const json::Value* mode = body.find("mode");
  if (mode == nullptr || mode->type != json::Type::String) {
    return jsonReply(400, errorJson("missing field \"mode\" (\"fill\" or \"step\")"));
  }
  const std::string m = mode->asString();
  json::Value out = json::Value::makeObject();
  if (m == "fill") {
    FillSolutionResult fill = fillSolution(*game_);
    out.set("ok", yes(fill.ok));
    if (fill.ok) {
      out.set("message", str(fill.message));
      out.set("wrongCells", intArray(fill.wrongCells));
    } else {
      out.set("error", str(fill.error));
    }
  } else if (m == "step") {
    StepSolveResult step = stepSolve(*game_);
    out.set("ok", yes(step.ok));
    if (step.ok) {
      out.set("explanation", str(step.explanation));
      out.set("cell", num(step.cell));
      out.set("digit", num(step.digit));
      out.set("solved", yes(step.solved));
      out.set("fromLogic", yes(step.fromLogic));
    } else {
      out.set("error", str(step.error));
    }
  } else {
    return jsonReply(400, errorJson("mode must be \"fill\" or \"step\""));
  }
  out.set("state", stateValue());
  return jsonReply(200, out);
}

// The page calls this when the tab becomes hidden or visible again; while
// paused the timer simply does not advance (tickLocked).
HttpResponse GameApi::handlePause(const json::Value& body) {
  const json::Value* p = body.find("paused");
  if (p == nullptr || p->type != json::Type::Bool) {
    return jsonReply(400, errorJson("missing field \"paused\" (bool)"));
  }
  paused_ = p->asBool();
  json::Value out = json::Value::makeObject();
  out.set("ok", yes(true));
  out.set("paused", yes(paused_));
  out.set("state", stateValue());
  return jsonReply(200, out);
}

// --- item 6: the assist setting and Try mode --------------------------------

HttpResponse GameApi::handleAssist(const json::Value& body) {
  const json::Value* m = body.find("mode");
  if (m == nullptr || m->type != json::Type::String) {
    return jsonReply(400, errorJson("missing field \"mode\" (classic, notes or lazy)"));
  }
  AssistMode mode = AssistMode::Classic;
  if (!parseAssistMode(m->asString(), &mode)) {
    return jsonReply(400, errorJson("mode must be classic, notes or lazy"));
  }
  assistMode_ = mode;
  if (game_.has_value()) game_->setAssistMode(mode);
  json::Value out = json::Value::makeObject();
  out.set("ok", yes(true));
  out.set("mode", str(assistModeName(mode)));
  out.set("state", stateValue());
  return jsonReply(200, out);
}

HttpResponse GameApi::handleTry(const json::Value& body) {
  const json::Value* p = body.find("on");
  if (p == nullptr || p->type != json::Type::Bool) {
    return jsonReply(400, errorJson("missing field \"on\" (bool)"));
  }
  const bool on = p->asBool();
  if (!on && game_.has_value() && game_->hasGuesses()) {
    // Guesses in limbo would confuse the next game; resolve them first.
    return jsonReply(400, errorJsonWithState(
        "Keep or discard your guesses before turning Try mode off.",
        stateValue()));
  }
  trySetting_ = on;
  if (game_.has_value()) game_->setTryMode(on);
  json::Value out = json::Value::makeObject();
  out.set("ok", yes(true));
  out.set("on", yes(on));
  out.set("state", stateValue());
  return jsonReply(200, out);
}

HttpResponse GameApi::handleKeep() {
  if (!game_.has_value()) {
    return jsonReply(404, errorJson("no puzzle loaded"));
  }
  const bool any = game_->keepGuesses();
  json::Value out = json::Value::makeObject();
  out.set("ok", yes(true));
  out.set("kept", yes(any));
  out.set("message", str(any ? "Guesses kept as your digits."
                             : "No guesses to keep."));
  out.set("state", stateValue());
  return jsonReply(200, out);
}

HttpResponse GameApi::handleDiscard() {
  if (!game_.has_value()) {
    return jsonReply(404, errorJson("no puzzle loaded"));
  }
  const bool any = game_->discardGuesses();
  json::Value out = json::Value::makeObject();
  out.set("ok", yes(true));
  out.set("discarded", yes(any));
  out.set("message", str(any ? "Guesses discarded; the board is as it was."
                             : "No guesses to discard."));
  out.set("state", stateValue());
  return jsonReply(200, out);
}

// Item 7: import a puzzle from pasted text. The parser's own error is the
// error message (it names the line and what it expected); the solution
// count is reported honestly — the search stops at two, so "multiple"
// means "at least two". A puzzle with no solution is never loaded.
HttpResponse GameApi::handleImport(const json::Value& body) {
  const json::Value* text = body.find("text");
  if (text == nullptr || text->type != json::Type::String) {
    return jsonReply(400, errorJson("missing field \"text\""));
  }
  std::string err;
  auto board = parsePuzzleText(text->asString(), &err);
  if (!board) {
    return jsonReply(400, errorJson(err));
  }
  const SolveOutcome out = solvePuzzle(*board);
  std::string solutions;
  switch (out.result) {
    case SolveResult::None:     solutions = "none"; break;
    case SolveResult::Unique:   solutions = "one"; break;
    case SolveResult::Multiple: solutions = "multiple"; break;
    case SolveResult::Limit:    solutions = "unknown"; break;
  }

  bool load = false;
  const json::Value* want = body.find("load");
  if (want != nullptr && want->type == json::Type::Bool) {
    load = want->asBool();
  }

  json::Value report = json::Value::makeObject();
  report.set("ok", yes(true));
  report.set("solutions", str(solutions));
  report.set("rows", num(static_cast<double>(board->rows())));
  report.set("cols", num(static_cast<double>(board->cols())));
  if (!load) return jsonReply(200, report);

  if (solutions == "none") {
    return jsonReply(400,
                    errorJson("This puzzle has no solution; nothing was loaded."));
  }
  game_ = GameState(std::move(*board));
  // The play settings (item 6) carry over to the imported puzzle.
  game_->setAssistMode(assistMode_);
  game_->setTryMode(trySetting_);
  currentId_ = "imported";
  currentDifficulty_ = "";
  lastTick_ = std::chrono::steady_clock::now();
  persistLocked();
  std::string message = "Imported: the puzzle has exactly one solution.";
  if (solutions == "multiple") {
    message = "Imported: more than one solution fits — the puzzle is not "
              "unique.";
  } else if (solutions == "unknown") {
    message = "Imported: the search could not finish, so the number of "
              "solutions is unknown.";
  }
  report.set("message", str(message));
  report.set("state", stateValue());
  return jsonReply(200, report);
}

// stateValue() (the JSON serialization of the whole game) lives in
// game_api_state.cpp.

HttpResponse GameApi::stateResponse() const {
  json::Value out = json::Value::makeObject();
  out.set("ok", yes(true));
  out.set("state", stateValue());
  return jsonReply(200, out);
}

}  // namespace kakuro
