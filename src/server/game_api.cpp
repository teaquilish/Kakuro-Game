#include "server/game_api.h"

#include <algorithm>
#include <filesystem>

#include "core/board.h"
#include "core/combinations.h"
#include "core/helpers.h"
#include "core/parser.h"
#include "core/rules.h"

namespace kakuro {
namespace {

// --- small JSON helpers ------------------------------------------------------

json::Value num(double v) { return json::Value::makeNumber(v); }
json::Value yes(bool v) { return json::Value::makeBool(v); }
json::Value str(const std::string& v) { return json::Value::makeString(v); }

json::Value intArray(const std::vector<int>& values) {
  json::Value arr = json::Value::makeArray();
  for (int v : values) arr.push(num(v));
  return arr;
}

json::Value errorJson(const std::string& message) {
  json::Value v = json::Value::makeObject();
  v.set("ok", yes(false));
  v.set("error", str(message));
  return v;
}

// A "nothing to do" answer that still carries the current state, so the
// page never needs a second request.
json::Value errorJsonWithState(const std::string& message,
                               const json::Value& state) {
  json::Value v = errorJson(message);
  v.set("state", state);
  return v;
}

HttpResponse jsonReply(int status, const json::Value& v) {
  return HttpResponse::json(status, json::serialize(v));
}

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

// Required integer field; rejects missing, non-number and fractional values.
bool getIntField(const json::Value& body, const std::string& key, int* out,
                 std::string* err) {
  const json::Value* v = body.find(key);
  if (v == nullptr || v->type != json::Type::Number) {
    *err = "missing or non-number field \"" + key + "\"";
    return false;
  }
  double d = v->asNumber();
  int i = v->asInt();
  if (d != static_cast<double>(i)) {
    *err = "field \"" + key + "\" must be an integer";
    return false;
  }
  *out = i;
  return true;
}

bool isDifficulty(const std::string& s) {
  return s == "easy" || s == "medium" || s == "hard";
}

// Endpoints that take a POST body. Unknown paths must answer 404 before
// the method check, so that "GET /api/nothing" is a 404, not a 405.
bool isPostEndpoint(const std::string& path) {
  return path == "/api/load" || path == "/api/new" || path == "/api/digit" ||
         path == "/api/notes" || path == "/api/notes/auto" ||
         path == "/api/undo" || path == "/api/redo" ||
         path == "/api/restart" || path == "/api/hint" ||
         path == "/api/check" || path == "/api/solve";
}

}  // namespace

GameApi::GameApi(std::string puzzlesDir)
    : puzzlesDir_(std::move(puzzlesDir)),
      rng_(std::random_device{}()),
      lastTick_(std::chrono::steady_clock::now()) {
  scanLibrary();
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
  // The timer does not run while the puzzle is won.
  if (game_.has_value() && delta > 0 && !game_->won()) {
    game_->addElapsedMs(delta);
  }
}

HttpResponse GameApi::handle(const HttpRequest& req) {
  std::lock_guard<std::mutex> lock(mu_);
  tickLocked();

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
  // Generation arrives in phase 7; say so honestly until then.
  if (path == "/api/generate" || path == "/api/generate/cancel" ||
      path == "/api/generate/status") {
    return jsonReply(501,
                     errorJson("puzzle generation arrives in phase 7"));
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
  if (!game_->setDigit(row, col, digit)) {
    // False only when nothing would change; that is a harmless no-op.
    const Cell& cell = board.cell(row, col);
    if (cell.digit != digit || cell.notes != 0) {
      return jsonReply(400, errorJson("could not change that cell"));
    }
  }
  return stateResponse();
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
  int level = 0;
  std::string err;
  if (!getIntField(body, "level", &level, &err)) {
    return jsonReply(400, errorJson(err));
  }
  if (level < 1 || level > 3) {
    return jsonReply(400, errorJson("hint level must be 1, 2 or 3"));
  }
  HintResult hint = giveHint(*game_, level);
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

json::Value GameApi::stateValue() const {
  if (!game_.has_value()) return json::Value{};  // null
  const GameState& gs = *game_;
  const Board& board = gs.board();

  json::Value s = json::Value::makeObject();
  s.set("rows", num(board.rows()));
  s.set("cols", num(board.cols()));

  json::Value cells = json::Value::makeArray();
  for (const Cell& c : board.cells()) {
    json::Value v = json::Value::makeObject();
    v.set("kind", str(kindName(c.kind)));
    v.set("clueDown", num(c.clueDown));
    v.set("clueAcross", num(c.clueAcross));
    v.set("digit", num(c.digit));
    v.set("notes", num(c.notes));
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
    // Every combination for this clue, and the ones that still fit the
    // digits entered so far. The page shows all of them and strikes out
    // the impossible ones; it never computes combinations itself.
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
  s.set("timerMs", num(static_cast<double>(gs.elapsedMs())));
  s.set("won", yes(gs.won()));
  s.set("winTimeMs", num(static_cast<double>(gs.winTimeMs())));
  s.set("revealed", yes(gs.revealed()));
  s.set("canUndo", yes(gs.canUndo()));
  s.set("canRedo", yes(gs.canRedo()));
  s.set("moveCount", num(static_cast<double>(gs.moveCount())));

  json::Value puzzle = json::Value::makeObject();
  puzzle.set("id", str(currentId_));
  puzzle.set("difficulty", str(currentDifficulty_));
  s.set("puzzle", puzzle);
  return s;
}

HttpResponse GameApi::stateResponse() const {
  json::Value out = json::Value::makeObject();
  out.set("ok", yes(true));
  out.set("state", stateValue());
  return jsonReply(200, out);
}

}  // namespace kakuro
