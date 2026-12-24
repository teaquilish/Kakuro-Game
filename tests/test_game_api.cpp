// End-to-end tests for the game endpoints: a real server, real sockets and
// real JSON, driving a whole game through the API.
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <future>
#include <string>
#include <thread>

#include "server/json.h"
#include "server/server.h"
#include "test_client.h"
#include "test_framework.h"

namespace {

using kakuro::json::Type;
using kakuro::json::Value;
using kakuro::Server;
using kakuro::ServerConfig;
using test_client::Result;

// The spec's unique-solution puzzle. Solution: (1,1)=1, (1,2)=2,
// (2,1)=3, (2,2)=1.
const char* kSpecPuzzle =
    "# 4\\ 3\\\n"
    "\\3 . .\n"
    "\\4 . .\n";

std::string makeTempDir() {
  char tmpl[] = "/tmp/kakuro_api_test_XXXXXX";
  char* p = ::mkdtemp(tmpl);
  return p != nullptr ? std::string(p) : std::string();
}

void writeText(const std::string& path, const std::string& content) {
  std::ofstream out(path, std::ios::binary);
  out << content;
}

class Fixture {
 public:
  // dir: reuse an existing layout instead of making a temp one (two
  // servers can share it, e.g. to test autosave across restarts).
  explicit Fixture(uint16_t base, bool withPuzzles = true,
                   const std::string& dir = "",
                   const std::string& savePath = "") {
    namespace fs = std::filesystem;
    if (dir.empty()) {
      dir_ = makeTempDir();
      ownDir_ = true;
    } else {
      dir_ = dir;
      ownDir_ = false;
    }
    // Idempotent: a shared dir keeps what the first server wrote.
    fs::create_directories(dir_ + "/web");
    writeText(dir_ + "/web/index.html",
              "<!doctype html><title>t</title>"
              "<script id=\"initial-state\" type=\"application/json\">"
              "null</script>");
    if (withPuzzles) {
      fs::create_directories(dir_ + "/puzzles/easy");
      fs::create_directories(dir_ + "/puzzles/medium");
      writeText(dir_ + "/puzzles/easy/spec_unique.kakuro", kSpecPuzzle);
      writeText(dir_ + "/puzzles/medium/spec_unique.kakuro", kSpecPuzzle);
    }
    cfg_.webDir = dir_ + "/web";
    cfg_.puzzlesDir = dir_ + "/puzzles";
    cfg_.savePath = savePath;
    cfg_.portStart = base;
    cfg_.portEnd = static_cast<uint16_t>(base + 10);
    std::string err;
    started_ = server_.start(cfg_, &err);
    if (!started_) std::cerr << "server start failed: " << err << "\n";
    future_ = std::async(std::launch::async, [this] { server_.run(); });
  }

  ~Fixture() {
    server_.requestStop();
    if (future_.valid()) future_.wait();
    if (ownDir_) {
      std::error_code ec;
      std::filesystem::remove_all(dir_, ec);
    }
  }

  Fixture(const Fixture&) = delete;
  Fixture& operator=(const Fixture&) = delete;

  bool started() const { return started_; }
  uint16_t port() const { return server_.port(); }

 private:
  std::string dir_;
  bool ownDir_ = false;
  ServerConfig cfg_;
  Server server_;
  std::future<void> future_;
  bool started_ = false;
};

// --- response helpers ---------------------------------------------------------

Value parseBody(const Result& r, const char* what) {
  Value v;
  std::string err;
  if (!kakuro::json::parse(r.body, &v, &err)) {
    std::cerr << what << ": bad JSON: " << err << " body=" << r.body << "\n";
  }
  return v;
}

// The state member of a response, or nullptr when absent/null.
const Value* stateOf(const Value& resp) {
  const Value* s = resp.find("state");
  if (s == nullptr || s->type == Type::Null) return nullptr;
  return s;
}

int cellDigit(const Value& state, int r, int c) {
  const Value* cells = state.find("cells");
  const Value* cols = state.find("cols");
  if (cells == nullptr || cols == nullptr) return -1;
  int idx = r * cols->asInt() + c;
  if (idx < 0 || idx >= static_cast<int>(cells->asArray().size())) return -1;
  const Value* digit = cells->asArray()[static_cast<size_t>(idx)].find("digit");
  return digit != nullptr ? digit->asInt(-1) : -1;
}

int cellNotes(const Value& state, int r, int c) {
  const Value* cells = state.find("cells");
  const Value* cols = state.find("cols");
  if (cells == nullptr || cols == nullptr) return -1;
  int idx = r * cols->asInt() + c;
  if (idx < 0 || idx >= static_cast<int>(cells->asArray().size())) return -1;
  const Value* notes = cells->asArray()[static_cast<size_t>(idx)].find("notes");
  return notes != nullptr ? notes->asInt(-1) : -1;
}

Result postJson(Fixture& f, const std::string& path, const std::string& body) {
  return test_client::post(f.port(), path, body);
}

void loadSpec(Fixture& f) {
  Result r = postJson(f, "/api/load", R"({"id": "easy/spec_unique.kakuro"})");
  CHECK_EQ(r.status, 200);
}

double timerMsOf(Fixture& f) {
  Result r = test_client::get(f.port(), "/api/state");
  Value v = parseBody(r, "state");
  const Value* s = stateOf(v);
  return s != nullptr ? s->find("timerMs")->asNumber() : -1.0;
}

// --- tests ----------------------------------------------------------------------

void testNoGameAtStart(Fixture& f) {
  Result r = test_client::get(f.port(), "/api/state");
  CHECK_EQ(r.status, 200);
  Value v = parseBody(r, "state");
  CHECK(v.find("ok") != nullptr && v.find("ok")->asBool());
  CHECK(stateOf(v) == nullptr);  // no game yet

  // Actions need a game.
  Result d = postJson(f, "/api/digit", R"({"row":1,"col":1,"digit":1})");
  CHECK_EQ(d.status, 404);

  // The page embeds state and puzzle list so the first paint works without
  // waiting for a request.
  Result page = test_client::get(f.port(), "/");
  CHECK_EQ(page.status, 200);
  CHECK(page.body.find("\"state\":null") != std::string::npos);
  CHECK(page.body.find("\"puzzles\":[{\"id\":\"easy/spec_unique.kakuro\"") !=
        std::string::npos);
}

void testPuzzleList(Fixture& f) {
  Result r = test_client::get(f.port(), "/api/puzzles");
  CHECK_EQ(r.status, 200);
  Value v = parseBody(r, "puzzles");
  const Value* list = v.find("puzzles");
  CHECK(list != nullptr);
  if (list == nullptr) return;
  CHECK_EQ(list->asArray().size(), 2u);
  CHECK_EQ(list->asArray()[0].find("id")->asString(),
           std::string("easy/spec_unique.kakuro"));
  CHECK_EQ(list->asArray()[0].find("difficulty")->asString(),
           std::string("easy"));
  CHECK_EQ(list->asArray()[1].find("id")->asString(),
           std::string("medium/spec_unique.kakuro"));
}

void testLoadAndState(Fixture& f) {
  loadSpec(f);
  Result r = test_client::get(f.port(), "/api/state");
  Value v = parseBody(r, "state");
  const Value* s = stateOf(v);
  CHECK(s != nullptr);
  if (s == nullptr) return;
  CHECK_EQ(s->find("rows")->asInt(), 3);
  CHECK_EQ(s->find("cols")->asInt(), 3);
  CHECK_EQ(s->find("cells")->asArray().size(), 9u);
  // Cell kinds and clues.
  const auto& cells = s->find("cells")->asArray();
  CHECK_EQ(cells[0].find("kind")->asString(), std::string("black"));
  // (0,1) is "4\": down clue 4, no across clue.
  CHECK_EQ(cells[1].find("kind")->asString(), std::string("clue"));
  CHECK_EQ(cells[1].find("clueDown")->asInt(), 4);
  CHECK_EQ(cells[1].find("clueAcross")->asInt(), 0);
  // (1,0) is "\3": across clue 3, no down clue.
  CHECK_EQ(cells[3].find("kind")->asString(), std::string("clue"));
  CHECK_EQ(cells[3].find("clueAcross")->asInt(), 3);
  CHECK_EQ(cells[3].find("clueDown")->asInt(), 0);
  CHECK_EQ(cells[4].find("kind")->asString(), std::string("white"));
  // Four runs of two cells each; every one currently fits exactly one
  // combination.
  const Value* runs = s->find("runs");
  CHECK(runs != nullptr);
  if (runs == nullptr) return;
  CHECK_EQ(runs->asArray().size(), 4u);
  for (const Value& run : runs->asArray()) {
    CHECK_EQ(run.find("cells")->asArray().size(), 2u);
    CHECK_EQ(run.find("fits")->asArray().size(), 1u);
    // Every fitting combination is also in the full list.
    CHECK(run.find("combos")->asArray().size() >=
          run.find("fits")->asArray().size());
    CHECK(run.find("status")->asString() == "empty" ||
          run.find("status")->asString() == "partial");
  }
  CHECK(s->find("flagged")->asArray().empty());
  CHECK(!s->find("won")->asBool());
  CHECK(!s->find("revealed")->asBool());
  CHECK(!s->find("canUndo")->asBool());
  CHECK_EQ(s->find("puzzle")->find("id")->asString(),
           std::string("easy/spec_unique.kakuro"));
  CHECK_EQ(s->find("puzzle")->find("difficulty")->asString(),
           std::string("easy"));

  // With a game loaded, the served page embeds the state itself.
  Result page = test_client::get(f.port(), "/");
  CHECK_EQ(page.status, 200);
  CHECK(page.body.find("\"rows\":3") != std::string::npos);
}

void testDigitFlow(Fixture& f) {
  loadSpec(f);
  // Enter the solution digit by digit; the state comes back with each one.
  Result r = postJson(f, "/api/digit", R"({"row":1,"col":1,"digit":1})");
  CHECK_EQ(r.status, 200);
  Value v = parseBody(r, "digit");
  const Value* s = stateOf(v);
  CHECK(s != nullptr);
  if (s == nullptr) return;
  CHECK_EQ(cellDigit(*s, 1, 1), 1);

  // Same digit again: a harmless no-op, still ok.
  CHECK_EQ(postJson(f, "/api/digit", R"({"row":1,"col":1,"digit":1})").status,
           200);
  // Clearing works.
  Result cleared =
      postJson(f, "/api/digit", R"({"row":1,"col":1,"digit":0})");
  CHECK_EQ(cleared.status, 200);
  Value cv = parseBody(cleared, "digit clear");
  CHECK(stateOf(cv) != nullptr);
  CHECK_EQ(cellDigit(*stateOf(cv), 1, 1), 0);

  // Errors: black cell, out of range, bad digit, missing fields.
  CHECK_EQ(postJson(f, "/api/digit", R"({"row":0,"col":0,"digit":1})").status,
           400);
  CHECK_EQ(postJson(f, "/api/digit", R"({"row":9,"col":0,"digit":1})").status,
           400);
  CHECK_EQ(postJson(f, "/api/digit", R"({"row":1,"col":1,"digit":10})").status,
           400);
  CHECK_EQ(postJson(f, "/api/digit", R"({"row":1,"col":1})").status, 400);
  CHECK_EQ(postJson(f, "/api/digit", R"({"row":1.5,"col":1,"digit":1})").status,
           400);
}

void testNotes(Fixture& f) {
  loadSpec(f);
  // Toggle note 5 on (1,1): bit 4 set.
  Result r = postJson(f, "/api/notes", R"({"row":1,"col":1,"digit":5})");
  CHECK_EQ(r.status, 200);
  Value v = parseBody(r, "notes");
  const Value* s = stateOf(v);
  CHECK(s != nullptr);
  if (s == nullptr) return;
  CHECK_EQ(cellNotes(*s, 1, 1), 16);
  // Toggle again: off.
  Result r2 = postJson(f, "/api/notes", R"({"row":1,"col":1,"digit":5})");
  CHECK_EQ(cellNotes(*stateOf(parseBody(r2, "notes2")), 1, 1), 0);
  // Set it, then clear via clearNotes.
  postJson(f, "/api/notes", R"({"row":1,"col":1,"digit":5})");
  Result r3 =
      postJson(f, "/api/notes", R"({"row":1,"col":1,"clearNotes":true})");
  CHECK_EQ(r3.status, 200);
  CHECK_EQ(cellNotes(*stateOf(parseBody(r3, "clear")), 1, 1), 0);
  // Notes on a filled cell are refused.
  postJson(f, "/api/digit", R"({"row":1,"col":2,"digit":2})");
  CHECK_EQ(postJson(f, "/api/notes", R"({"row":1,"col":2,"digit":3})").status,
           400);
  // Bad digit.
  CHECK_EQ(postJson(f, "/api/notes", R"({"row":1,"col":1,"digit":0})").status,
           400);
}

void testUndoRedo(Fixture& f) {
  postJson(f, "/api/restart", "");
  postJson(f, "/api/digit", R"({"row":1,"col":1,"digit":1})");
  Result u = postJson(f, "/api/undo", "");
  CHECK_EQ(u.status, 200);
  Value uv = parseBody(u, "undo");
  const Value* s = stateOf(uv);
  CHECK(s != nullptr);
  if (s == nullptr) return;
  CHECK_EQ(cellDigit(*s, 1, 1), 0);
  CHECK(!s->find("canUndo")->asBool());
  CHECK(s->find("canRedo")->asBool());
  Result rd = postJson(f, "/api/redo", "");
  CHECK_EQ(cellDigit(*stateOf(parseBody(rd, "redo")), 1, 1), 1);
  // Undo everything; then "nothing to undo" is an ok:false with state.
  postJson(f, "/api/undo", "");
  Result none = postJson(f, "/api/undo", "");
  Value nv = parseBody(none, "undo-none");
  CHECK_EQ(none.status, 200);
  CHECK(nv.find("ok") != nullptr && !nv.find("ok")->asBool());
  CHECK(stateOf(nv) != nullptr);
}

void testRestart(Fixture& f) {
  loadSpec(f);
  postJson(f, "/api/digit", R"({"row":1,"col":1,"digit":1})");
  postJson(f, "/api/solve", R"({"mode":"fill"})");  // sets revealed
  Result r = postJson(f, "/api/restart", "");
  CHECK_EQ(r.status, 200);
  Value v = parseBody(r, "restart");
  const Value* s = stateOf(v);
  CHECK(s != nullptr);
  if (s == nullptr) return;
  CHECK_EQ(cellDigit(*s, 1, 1), 0);
  CHECK(!s->find("revealed")->asBool());
  CHECK(!s->find("won")->asBool());
  CHECK_EQ(s->find("timerMs")->asNumber(), 0.0);
  CHECK_EQ(s->find("moveCount")->asInt(), 0);
}

void testTimerAdvances(Fixture& f) {
  loadSpec(f);
  std::this_thread::sleep_for(std::chrono::milliseconds(120));
  Result r = test_client::get(f.port(), "/api/state");
  Value v = parseBody(r, "state");
  const Value* s = stateOf(v);
  CHECK(s != nullptr);
  if (s == nullptr) return;
  CHECK(s->find("timerMs")->asNumber() >= 100.0);
}

// The session score: mistakes and hints are counted, restart clears them.
void testScoreCounters(Fixture& f) {
  loadSpec(f);
  postJson(f, "/api/digit", R"({"row":1,"col":1,"digit":2})");
  postJson(f, "/api/digit", R"({"row":1,"col":2,"digit":2})");
  postJson(f, "/api/hint", R"({"level":1})");
  Result r = test_client::get(f.port(), "/api/state");
  Value v = parseBody(r, "state");
  const Value* s = stateOf(v);
  CHECK(s != nullptr);
  if (s == nullptr) return;
  CHECK(s->find("mistakes")->asNumber() >= 1.0);
  CHECK(s->find("hintsUsed")->asNumber() >= 1.0);
  postJson(f, "/api/restart", "");
  Result r2 = test_client::get(f.port(), "/api/state");
  Value v2 = parseBody(r2, "state");
  const Value* s2 = stateOf(v2);
  CHECK(s2 != nullptr);
  if (s2 == nullptr) return;
  CHECK_EQ(s2->find("mistakes")->asNumber(), 0.0);
  CHECK_EQ(s2->find("hintsUsed")->asNumber(), 0.0);
}

// Autosave: a restart brings the game in progress back.
void testAutosaveRestores() {
  const std::string shared = makeTempDir();
  {
    Fixture f(19700, true, shared, shared + "/save.kakuro");
    if (!f.started()) return;
    loadSpec(f);
    postJson(f, "/api/digit", R"({"row":1,"col":1,"digit":1})");
    postJson(f, "/api/digit", R"({"row":1,"col":2,"digit":2})");
    postJson(f, "/api/notes", R"({"row":2,"col":1,"digit":1})");
  }  // the server stops here; the save file stays behind
  {
    Fixture f(19710, false, shared, shared + "/save.kakuro");
    if (!f.started()) return;
    Result r = test_client::get(f.port(), "/api/state");
    Value v = parseBody(r, "state");
    const Value* s = stateOf(v);
    CHECK(s != nullptr);
    if (s == nullptr) return;
    CHECK_EQ(cellDigit(*s, 1, 1), 1);
    CHECK_EQ(cellDigit(*s, 1, 2), 2);
    CHECK_EQ(cellNotes(*s, 2, 1), 1);
    // The restored game has no undo history (saves stay small).
    CHECK(!s->find("canUndo")->asBool());
  }
  std::error_code ec;
  std::filesystem::remove_all(shared, ec);
}

void testPauseStopsTimer(Fixture& f) {
  loadSpec(f);
  std::this_thread::sleep_for(std::chrono::milliseconds(150));
  double t1 = timerMsOf(f);
  CHECK_MSG(t1 >= 100.0, "timer did not run: " + std::to_string(t1));
  // Bad bodies.
  CHECK_EQ(postJson(f, "/api/pause", "{}").status, 400);
  CHECK_EQ(postJson(f, "/api/pause", R"({"paused":"yes"})").status, 400);
  // Paused: the timer must stand still.
  Result p = postJson(f, "/api/pause", R"({"paused":true})");
  CHECK_EQ(p.status, 200);
  Value pv = parseBody(p, "pause");
  CHECK(pv.find("paused")->asBool());
  double t2 = timerMsOf(f);
  std::this_thread::sleep_for(std::chrono::milliseconds(200));
  double t3 = timerMsOf(f);
  CHECK_MSG(t3 == t2,
            "paused timer moved: " + std::to_string(t2) + " -> " +
                std::to_string(t3));
  // Resumed: it runs again.
  CHECK_EQ(postJson(f, "/api/pause", R"({"paused":false})").status, 200);
  double t4 = timerMsOf(f);
  std::this_thread::sleep_for(std::chrono::milliseconds(150));
  double t5 = timerMsOf(f);
  CHECK_MSG(t5 > t4, "timer did not resume after unpause");
}

void testHintEndpoint(Fixture& f) {
  loadSpec(f);
  // Level 1: point without spoiling.
  Result r1 = postJson(f, "/api/hint", R"({"level":1})");
  CHECK_EQ(r1.status, 200);
  Value v1 = parseBody(r1, "hint1");
  CHECK(v1.find("ok")->asBool());
  CHECK(!v1.find("cells")->asArray().empty());
  CHECK(v1.find("message")->asString().find("only digit") == std::string::npos);
  // Level 2: explain.
  Result r2 = postJson(f, "/api/hint", R"({"level":2})");
  Value v2 = parseBody(r2, "hint2");
  CHECK(v2.find("ok")->asBool());
  CHECK(v2.find("message")->asString().find("3-across") != std::string::npos);
  // Level 3: fill (1,1) with 1, undoably, and mark it helper-filled.
  Result r3 = postJson(f, "/api/hint", R"({"level":3})");
  Value v3 = parseBody(r3, "hint3");
  CHECK(v3.find("ok")->asBool());
  CHECK_EQ(v3.find("fillDigit")->asInt(), 1);
  CHECK_EQ(cellDigit(*stateOf(v3), 1, 1), 1);
  const Value* s3 = stateOf(v3);
  CHECK(s3 != nullptr);
  if (s3 != nullptr) {
    const Value& cell = s3->find("cells")->asArray()[1 * 3 + 1];
    CHECK_EQ(cell.find("helper")->asInt(), 1);
  }
  // Player entry over the same cell clears the helper mark.
  postJson(f, "/api/digit", R"({"row":1,"col":1,"digit":1})");
  Result stTyped = test_client::get(f.port(), "/api/state");
  const Value* sTyped = stateOf(parseBody(stTyped, "state typed"));
  CHECK(sTyped != nullptr);
  if (sTyped != nullptr) {
    const Value& cell = sTyped->find("cells")->asArray()[1 * 3 + 1];
    CHECK_EQ(cellDigit(*sTyped, 1, 1), 1);
    CHECK_EQ(cell.find("helper")->asInt(), 0);
  }
  // Undo the re-entry, then the fill: the cell empties again.
  postJson(f, "/api/undo", "");
  postJson(f, "/api/undo", "");
  Result st = test_client::get(f.port(), "/api/state");
  Value vAfter = parseBody(st, "state after undo");
  const Value* sAfter = stateOf(vAfter);
  CHECK(sAfter != nullptr);
  if (sAfter != nullptr) CHECK_EQ(cellDigit(*sAfter, 1, 1), 0);
  // Bad level.
  CHECK_EQ(postJson(f, "/api/hint", R"({"level":4})").status, 400);
  CHECK_EQ(postJson(f, "/api/hint", "{}").status, 400);
}

void testCheckEndpoint(Fixture& f) {
  loadSpec(f);
  Result r1 = postJson(f, "/api/check", R"({"level":1})");
  CHECK_EQ(r1.status, 200);
  Value v1 = parseBody(r1, "check1");
  CHECK_EQ(v1.find("verdict")->asString(), std::string("solvable"));

  // (1,2)=1 breaks no visible rule but kills the position.
  postJson(f, "/api/digit", R"({"row":1,"col":2,"digit":1})");
  Result r3 = postJson(f, "/api/check", R"({"level":3})");
  Value v3 = parseBody(r3, "check3");
  CHECK_EQ(v3.find("verdict")->asString(), std::string("deadEnd"));
  const Value* wrong = v3.find("wrongCells");
  CHECK(wrong != nullptr);
  if (wrong != nullptr) {
    CHECK_EQ(wrong->asArray().size(), 1u);
    // (1,2) in a 3x3 grid is index 5.
    CHECK_EQ(wrong->asArray()[0].asInt(), 5);
  }
  // Area cells at level 2.
  Result r2 = postJson(f, "/api/check", R"({"level":2})");
  Value v2 = parseBody(r2, "check2");
  CHECK_EQ(v2.find("verdict")->asString(), std::string("deadEnd"));
  CHECK(!v2.find("areaCells")->asArray().empty());
  // Bad level.
  CHECK_EQ(postJson(f, "/api/check", R"({"level":9})").status, 400);
}

void testAssistEndpoint(Fixture& f) {
  loadSpec(f);
  // The setting travels: the state carries it, the page embeds it.
  Result r = postJson(f, "/api/assist", R"({"mode":"lazy"})");
  CHECK_EQ(r.status, 200);
  Value v = parseBody(r, "assist");
  const Value* s = stateOf(v);
  CHECK(s != nullptr);
  if (s == nullptr) return;
  CHECK_EQ(s->find("assist")->asString(), std::string("Lazy"));
  CHECK(s->find("winUsedLazy") != nullptr);
  // A typed digit now brings the forced cells with it, in one move.
  Result d = postJson(f, "/api/digit", R"({"row":1,"col":1,"digit":1})");
  CHECK_EQ(d.status, 200);
  Value dv = parseBody(d, "assist digit");
  const Value* ds = stateOf(dv);
  CHECK(ds != nullptr);
  if (ds == nullptr) return;
  CHECK_EQ(cellDigit(*ds, 1, 2), 2);
  CHECK_EQ(cellDigit(*ds, 2, 1), 3);
  const auto& cells = ds->find("cells")->asArray();
  CHECK_EQ(cells[5].find("helper")->asInt(), 1);  // the fills are tinted
  CHECK_EQ(cells[7].find("helper")->asInt(), 1);
  CHECK_EQ(cells[4].find("helper")->asInt(), 0);  // the typed cell is not
  // filledCells: the move's cells in order — typed first, then the batch.
  const Value* filled = dv.find("filledCells");
  CHECK(filled != nullptr);
  if (filled != nullptr) {
    CHECK_EQ(filled->asArray().size(), 3u);
    CHECK_EQ(filled->asArray()[0].asInt(), 4);
    CHECK_EQ(filled->asArray()[1].asInt(), 5);
    CHECK_EQ(filled->asArray()[2].asInt(), 7);
  }
  // One undo reverts the lot.
  Result u = postJson(f, "/api/undo", "");
  CHECK_EQ(u.status, 200);
  Value uv = parseBody(u, "assist undo");
  const Value* us = stateOf(uv);
  CHECK(us != nullptr);
  if (us == nullptr) return;
  CHECK_EQ(cellDigit(*us, 1, 1), 0);
  CHECK_EQ(cellDigit(*us, 1, 2), 0);
  CHECK_EQ(cellDigit(*us, 2, 1), 0);
  // Notes mode fills pencil notes instead of digits.
  CHECK_EQ(postJson(f, "/api/assist", R"({"mode":"notes"})").status, 200);
  Result n = postJson(f, "/api/digit", R"({"row":1,"col":1,"digit":1})");
  Value nv = parseBody(n, "assist notes");
  const Value* ns = stateOf(nv);
  CHECK(ns != nullptr);
  if (ns == nullptr) return;
  CHECK_EQ(cellDigit(*ns, 1, 2), 0);
  CHECK_EQ(cellNotes(*ns, 1, 2), 1 << 1);  // {2}
  CHECK_EQ(cellNotes(*ns, 2, 1), 1 << 2);  // {3}
  // The setting survives the change of puzzle...
  CHECK_EQ(postJson(f, "/api/assist", R"({"mode":"lazy"})").status, 200);
  postJson(f, "/api/load", R"({"id": "medium/spec_unique.kakuro"})");
  Result l = test_client::get(f.port(), "/api/state");
  Value lv = parseBody(l, "assist load");
  const Value* ls = stateOf(lv);
  CHECK(ls != nullptr);
  if (ls == nullptr) return;
  CHECK_EQ(ls->find("assist")->asString(), std::string("Lazy"));
  // ...and the page embeds it for the first paint.
  Result page = test_client::get(f.port(), "/");
  CHECK(page.body.find("\"assist\":\"Lazy\"") != std::string::npos);
  // Bad requests.
  CHECK_EQ(postJson(f, "/api/assist", R"({"mode":"turbo"})").status, 400);
  CHECK_EQ(postJson(f, "/api/assist", R"({})").status, 400);
  // Leave Classic and a fresh spec for the tests that follow.
  CHECK_EQ(postJson(f, "/api/assist", R"({"mode":"classic"})").status, 200);
  loadSpec(f);
}

void testTryModeEndpoint(Fixture& f) {
  loadSpec(f);
  // Try mode on: typed digits are guesses.
  Result r = postJson(f, "/api/try", R"({"on":true})");
  CHECK_EQ(r.status, 200);
  Value v = parseBody(r, "try on");
  const Value* s = stateOf(v);
  CHECK(s != nullptr);
  if (s == nullptr) return;
  CHECK_EQ(s->find("tryMode")->asBool(), true);
  // A guess does not count as a mistake, even when it breaks a run.
  Result d = postJson(f, "/api/digit", R"({"row":1,"col":1,"digit":5})");
  CHECK_EQ(d.status, 200);
  Value dv = parseBody(d, "try digit");
  const Value* ds = stateOf(dv);
  CHECK(ds != nullptr);
  if (ds == nullptr) return;
  CHECK_EQ(cellDigit(*ds, 1, 1), 5);
  CHECK_EQ(ds->find("cells")->asArray()[4].find("try")->asInt(), 1);
  CHECK_EQ(ds->find("mistakes")->asInt(), 0);
  // Check works inside try mode...
  CHECK_EQ(postJson(f, "/api/check", R"({"level":1})").status, 200);
  // ...but hint and solve wait for the guesses to be resolved.
  CHECK_EQ(postJson(f, "/api/hint", R"({"level":1})").status, 400);
  CHECK_EQ(postJson(f, "/api/solve", R"({"mode":"fill"})").status, 400);
  // Turning try mode off waits too.
  CHECK_EQ(postJson(f, "/api/try", R"({"on":false})").status, 400);
  // Discard restores the board exactly.
  Result disc = postJson(f, "/api/discard", "");
  CHECK_EQ(disc.status, 200);
  Value discv = parseBody(disc, "discard");
  const Value* dsc = stateOf(discv);
  CHECK(dsc != nullptr);
  if (dsc == nullptr) return;
  CHECK_EQ(discv.find("discarded")->asBool(), true);
  CHECK_EQ(cellDigit(*dsc, 1, 1), 0);
  CHECK_EQ(dsc->find("cells")->asArray()[4].find("try")->asInt(), 0);
  // No guesses: nothing to discard, still ok.
  Result disc2 = postJson(f, "/api/discard", "");
  Value disc2v = parseBody(disc2, "discard2");
  CHECK_EQ(disc2v.find("discarded")->asBool(), false);
  // A guess, kept: it stays as the player's own digit.
  CHECK_EQ(postJson(f, "/api/digit", R"({"row":1,"col":1,"digit":5})").status,
           200);
  Result keep = postJson(f, "/api/keep", "");
  Value keepv = parseBody(keep, "keep");
  const Value* kp = stateOf(keepv);
  CHECK(kp != nullptr);
  if (kp == nullptr) return;
  CHECK_EQ(keepv.find("kept")->asBool(), true);
  CHECK_EQ(cellDigit(*kp, 1, 1), 5);
  CHECK_EQ(kp->find("cells")->asArray()[4].find("try")->asInt(), 0);
  // Erase drops a single guess and restores what was there.
  CHECK_EQ(postJson(f, "/api/digit", R"({"row":1,"col":2,"digit":2})").status,
           200);  // a guess on (1,2)
  Result st = test_client::get(f.port(), "/api/state");
  Value stv = parseBody(st, "state2");
  const Value* st2 = stateOf(stv);
  CHECK(st2 != nullptr);
  if (st2 != nullptr) {
    CHECK_EQ(st2->find("cells")->asArray()[5].find("try")->asInt(), 1);
  }
  CHECK_EQ(postJson(f, "/api/digit", R"({"row":1,"col":2,"digit":0})").status,
           200);
  Result er = test_client::get(f.port(), "/api/state");
  Value ev = parseBody(er, "erase guess");
  const Value* es = stateOf(ev);
  CHECK(es != nullptr);
  if (es != nullptr) CHECK_EQ(cellDigit(*es, 1, 2), 0);
  // The setting survives the change of puzzle.
  postJson(f, "/api/load", R"({"id": "medium/spec_unique.kakuro"})");
  Result l = test_client::get(f.port(), "/api/state");
  Value lv = parseBody(l, "try load");
  CHECK_EQ(stateOf(lv)->find("tryMode")->asBool(), true);
  // Leave Try mode off and a fresh spec for the tests that follow.
  CHECK_EQ(postJson(f, "/api/try", R"({"on":false})").status, 200);
  loadSpec(f);
  Result bad = postJson(f, "/api/try", R"({"on":"yes"})");
  CHECK_EQ(bad.status, 400);
}

void testImport(Fixture& f) {
  loadSpec(f);
  // Missing text.
  CHECK_EQ(postJson(f, "/api/import", "{}").status, 400);
  // Unreadable text: the parser's own error comes back as the message.
  Result bad = postJson(f, "/api/import", R"({"text": "hello"})");
  CHECK_EQ(bad.status, 400);
  Value bv = parseBody(bad, "import bad");
  CHECK(bv.find("ok") != nullptr && !bv.find("ok")->asBool());
  CHECK(bv.find("error") != nullptr && !bv.find("error")->asString().empty());

  // The spec puzzle: one solution. A check (no load) changes nothing.
  const std::string specJson =
      R"({"text": "# 4\\ 3\\\n\\3 . .\n\\4 . .\n"})";
  Result one = postJson(f, "/api/import", specJson);
  CHECK_EQ(one.status, 200);
  Value ov = parseBody(one, "import one");
  CHECK_EQ(ov.find("solutions")->asString(), std::string("one"));
  CHECK_EQ(ov.find("rows")->asInt(), 3);
  Result st = test_client::get(f.port(), "/api/state");
  Value sv = parseBody(st, "after check");
  const Value* s = stateOf(sv);
  CHECK(s != nullptr);
  if (s != nullptr) {
    CHECK_EQ(s->find("puzzle")->find("id")->asString(),
             std::string("easy/spec_unique.kakuro"));
  }

  // A puzzle that parses but cannot be solved: the across sums 3/3 need
  // small digits, the down sums 3/17 need {1,2} and {8,9} in the same
  // cells. Reported as none, never loaded. (The parser itself rejects
  // impossible sums like 2 for two cells — that is a parse error above.)
  const std::string noneJson =
      R"({"text": "# 3\\ 17\\\n\\3 . .\n\\3 . .\n"})";
  Result n = postJson(f, "/api/import", noneJson);
  CHECK_EQ(n.status, 200);
  CHECK_EQ(parseBody(n, "import none").find("solutions")->asString(),
           std::string("none"));
  const std::string noneLoad =
      R"({"text": "# 3\\ 17\\\n\\3 . .\n\\3 . .\n", "load": true})";
  CHECK_EQ(postJson(f, "/api/import", noneLoad).status, 400);

  // Two solutions: reported as multiple; loading is allowed. The play
  // settings carry over to the imported puzzle.
  CHECK_EQ(postJson(f, "/api/assist", R"({"mode": "lazy"})").status, 200);
  const std::string multiJson =
      R"({"text": "# 3\\ 3\\\n\\3 . .\n\\3 . .\n", "load": true})";
  Result m = postJson(f, "/api/import", multiJson);
  CHECK_EQ(m.status, 200);
  Value mv = parseBody(m, "import multi");
  CHECK_EQ(mv.find("solutions")->asString(), std::string("multiple"));
  const Value* ms = stateOf(mv);
  CHECK(ms != nullptr);
  if (ms != nullptr) {
    CHECK_EQ(ms->find("puzzle")->find("id")->asString(),
             std::string("imported"));
    CHECK_EQ(ms->find("assist")->asString(), std::string("Lazy"));
  }
  // Back to a clean spec game for the tests that follow.
  CHECK_EQ(postJson(f, "/api/assist", R"({"mode": "classic"})").status, 200);
  loadSpec(f);
}

void testSolveFill(Fixture& f) {
  loadSpec(f);
  postJson(f, "/api/digit", R"({"row":1,"col":1,"digit":2})");  // wrong
  Result r = postJson(f, "/api/solve", R"({"mode":"fill"})");
  CHECK_EQ(r.status, 200);
  Value v = parseBody(r, "solve");
  CHECK(v.find("ok")->asBool());
  const Value* wrong = v.find("wrongCells");
  CHECK(wrong != nullptr);
  if (wrong != nullptr) {
    CHECK_EQ(wrong->asArray().size(), 1u);
    CHECK_EQ(wrong->asArray()[0].asInt(), 4);  // (1,1) in a 3x3 grid
  }
  const Value* s = stateOf(v);
  CHECK(s != nullptr);
  if (s == nullptr) return;
  CHECK(s->find("revealed")->asBool());
  CHECK(!s->find("won")->asBool());  // solving is not a win
  // The grid is full with the solution.
  CHECK_EQ(cellDigit(*s, 1, 1), 1);
  CHECK_EQ(cellDigit(*s, 1, 2), 2);
  CHECK_EQ(cellDigit(*s, 2, 1), 3);
  CHECK_EQ(cellDigit(*s, 2, 2), 1);
  // One undo removes the whole fill.
  postJson(f, "/api/undo", "");
  Result u = test_client::get(f.port(), "/api/state");
  Value vu = parseBody(u, "state after undo");
  const Value* su = stateOf(vu);
  CHECK(su != nullptr);
  if (su == nullptr) return;
  CHECK_EQ(cellDigit(*su, 1, 1), 2);  // the player's wrong digit is back
  CHECK_EQ(cellDigit(*su, 2, 2), 0);
  // Bad mode.
  CHECK_EQ(postJson(f, "/api/solve", R"({"mode":"nope"})").status, 400);
  CHECK_EQ(postJson(f, "/api/solve", "{}").status, 400);
}

void testSolveStep(Fixture& f) {
  postJson(f, "/api/restart", "");
  int steps = 0;
  bool solved = false;
  for (int i = 0; i < 10 && !solved; ++i) {
    Result r = postJson(f, "/api/solve", R"({"mode":"step"})");
    CHECK_EQ(r.status, 200);
    Value v = parseBody(r, "step");
    CHECK(v.find("ok")->asBool());
    if (!v.find("ok")->asBool()) return;
    CHECK(!v.find("explanation")->asString().empty());
    CHECK(v.find("digit")->asInt() >= 1);
    ++steps;
    solved = v.find("solved")->asBool();
  }
  CHECK_EQ(steps, 4);
  CHECK(solved);
  // Step-solving the whole grid does not count as a win either.
  Result st = test_client::get(f.port(), "/api/state");
  Value vStep = parseBody(st, "state");
  const Value* s = stateOf(vStep);
  CHECK(s != nullptr);
  if (s == nullptr) return;
  CHECK(!s->find("won")->asBool());
  postJson(f, "/api/restart", "");
}

void testAutoNotesEndpoint(Fixture& f) {
  postJson(f, "/api/restart", "");
  Result r = postJson(f, "/api/notes/auto", R"({"overwrite":false})");
  CHECK_EQ(r.status, 200);
  Value v = parseBody(r, "auto");
  CHECK(v.find("ok")->asBool());
  CHECK(!v.find("wouldOverwrite")->asBool());
  CHECK_EQ(v.find("filledCells")->asArray().size(), 4u);
  const Value* s = stateOf(v);
  CHECK(s != nullptr);
  if (s == nullptr) return;
  // (1,1) can only be 1; (1,2) can be 1 or 2; (2,1) can be 1 or 3.
  CHECK_EQ(cellNotes(*s, 1, 1), 1);
  CHECK_EQ(cellNotes(*s, 1, 2), 3);
  CHECK_EQ(cellNotes(*s, 2, 1), 5);
  // Undo removes them all.
  postJson(f, "/api/undo", "");
  Result u = test_client::get(f.port(), "/api/state");
  CHECK_EQ(cellNotes(*stateOf(parseBody(u, "st")), 1, 1), 0);

  // The player's own notes are kept unless overwrite is asked for.
  postJson(f, "/api/notes", R"({"row":1,"col":1,"digit":5})");
  Result ow = postJson(f, "/api/notes/auto", R"({"overwrite":false})");
  Value owv = parseBody(ow, "auto-ow");
  CHECK(owv.find("ok")->asBool());
  CHECK(owv.find("wouldOverwrite")->asBool());
  CHECK_EQ(cellNotes(*stateOf(owv), 1, 1), 16);  // the player's 5 survived
  Result rep = postJson(f, "/api/notes/auto", R"({"overwrite":true})");
  Value repv = parseBody(rep, "auto-replace");
  CHECK(!repv.find("wouldOverwrite")->asBool());
  CHECK_EQ(cellNotes(*stateOf(repv), 1, 1), 1);
  // Bad overwrite value.
  CHECK_EQ(postJson(f, "/api/notes/auto", R"({"overwrite":"yes"})").status,
           400);
}

void testWinDetection(Fixture& f) {
  postJson(f, "/api/restart", "");
  postJson(f, "/api/digit", R"({"row":1,"col":1,"digit":1})");
  postJson(f, "/api/digit", R"({"row":1,"col":2,"digit":2})");
  postJson(f, "/api/digit", R"({"row":2,"col":1,"digit":3})");
  Result last = postJson(f, "/api/digit", R"({"row":2,"col":2,"digit":1})");
  CHECK_EQ(last.status, 200);
  Value v = parseBody(last, "win");
  const Value* s = stateOf(v);
  CHECK(s != nullptr);
  if (s == nullptr) return;
  CHECK(s->find("won")->asBool());
  CHECK(s->find("winTimeMs")->asNumber() >= 0.0);
  // Every run is complete; nothing is flagged.
  CHECK(s->find("flagged")->asArray().empty());
  for (const Value& run : s->find("runs")->asArray()) {
    CHECK_EQ(run.find("status")->asString(), std::string("complete"));
  }
  postJson(f, "/api/restart", "");
}

void testBadRequests(Fixture& f) {
  // Broken JSON.
  CHECK_EQ(postJson(f, "/api/digit", "{").status, 400);
  // Non-object body.
  CHECK_EQ(postJson(f, "/api/digit", "[1,2]").status, 400);
  // Missing id.
  CHECK_EQ(postJson(f, "/api/load", "{}").status, 400);
  // Unknown id.
  CHECK_EQ(postJson(f, "/api/load", R"({"id":"nope.kakuro"})").status, 404);
  // New puzzle: bad difficulty, missing difficulty, empty hard shelf.
  CHECK_EQ(postJson(f, "/api/new", R"({"difficulty":"weird"})").status, 400);
  CHECK_EQ(postJson(f, "/api/new", "{}").status, 400);
  CHECK_EQ(postJson(f, "/api/new", R"({"difficulty":"hard"})").status, 404);
  // Valid new-puzzle request loads an easy one.
  Result n = postJson(f, "/api/new", R"({"difficulty":"easy"})");
  CHECK_EQ(n.status, 200);
  Value nv = parseBody(n, "new");
  const Value* s = stateOf(nv);
  CHECK(s != nullptr);
  if (s != nullptr) {
    CHECK_EQ(s->find("puzzle")->find("difficulty")->asString(),
             std::string("easy"));
  }
  // Wrong methods on known endpoints.
  CHECK_EQ(test_client::get(f.port(), "/api/undo").status, 405);
  CHECK_EQ(test_client::get(f.port(), "/api/state").status, 200);
  // Generation endpoints: method discipline only; the real flow is
  // covered by testGenerate.
  CHECK_EQ(test_client::get(f.port(), "/api/generate").status, 405);
  CHECK_EQ(postJson(f, "/api/generate/status", "{}").status, 405);
  // Unknown endpoint.
  CHECK_EQ(postJson(f, "/api/unknown", "{}").status, 404);
  CHECK_EQ(test_client::get(f.port(), "/api/nothing").status, 404);
}

// A red run must carry the rules engine's plain-language reason.
void testRedRunExplains(Fixture& f) {
  loadSpec(f);
  postJson(f, "/api/digit", R"({"row":1,"col":1,"digit":2})");
  postJson(f, "/api/digit", R"({"row":1,"col":2,"digit":2})");
  Result r = test_client::get(f.port(), "/api/state");
  Value v = parseBody(r, "state");
  const Value* s = stateOf(v);
  CHECK(s != nullptr);
  if (s == nullptr) return;
  bool found = false;
  for (const Value& run : s->find("runs")->asArray()) {
    if (run.find("status")->asString() != "duplicate") continue;
    const Value* why = run.find("reason");
    CHECK(why != nullptr);
    if (why != nullptr) {
      CHECK(why->asString().find("Two 2s in the 3-across run") !=
            std::string::npos);
    }
    found = true;
  }
  CHECK(found);
  postJson(f, "/api/restart", "");  // leave a clean board for later tests
}

void testGenerate(Fixture& f) {
  // --- validation ---
  CHECK_EQ(postJson(f, "/api/generate", "{}").status, 400);
  CHECK_EQ(postJson(f, "/api/generate", R"({"difficulty":"weird"})").status,
           400);
  CHECK_EQ(postJson(f, "/api/generate", R"({"difficulty":"easy","size":3})")
               .status,
           400);
  CHECK_EQ(postJson(f, "/api/generate", R"({"difficulty":"easy","size":99})")
               .status,
           400);
  CHECK_EQ(postJson(f, "/api/generate", R"({"difficulty":"easy","seed":-1})")
               .status,
           400);
  // Nothing runs yet.
  CHECK_EQ(postJson(f, "/api/generate/cancel", "{}").status, 404);
  Result st0 = test_client::get(f.port(), "/api/generate/status");
  CHECK_EQ(st0.status, 200);
  Value v0 = parseBody(st0, "status");
  const Value* job0 = v0.find("job");
  CHECK(job0 != nullptr);
  if (job0 != nullptr) {
    CHECK_EQ(job0->find("phase")->asString(), std::string("idle"));
  }

  // --- a real job runs; the finished puzzle becomes the game ---
  Result g = postJson(f, "/api/generate",
                      R"({"difficulty":"easy","size":5,"timeLimitMs":4000})");
  CHECK_EQ(g.status, 200);
  Value gv = parseBody(g, "generate");
  CHECK(gv.find("ok")->asBool());
  CHECK(gv.find("jobId")->asNumber() >= 1.0);
  // A second job while one runs is refused. The first job needs far
  // longer than the milliseconds between these two requests.
  CHECK_EQ(postJson(f, "/api/generate", R"({"difficulty":"easy"})").status,
           409);
  std::string phase;
  for (int i = 0; i < 100; ++i) {
    Result st = test_client::get(f.port(), "/api/generate/status");
    Value stv = parseBody(st, "status");
    const Value* job = stv.find("job");
    if (job == nullptr) break;
    phase = job->find("phase")->asString();
    if (phase != "running") break;
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  CHECK_MSG(phase == "done", "generation phase = " + phase);
  if (phase != "done") return;
  Result stateRes = test_client::get(f.port(), "/api/state");
  Value stateV = parseBody(stateRes, "state");
  const Value* s = stateOf(stateV);
  CHECK(s != nullptr);
  if (s == nullptr) return;
  CHECK_EQ(s->find("rows")->asInt(), 5);
  CHECK_EQ(s->find("cols")->asInt(), 5);
  CHECK_EQ(s->find("puzzle")->find("difficulty")->asString(),
           std::string("easy"));
  CHECK(s->find("puzzle")->find("id")->asString().rfind("generated/", 0) == 0);

  // --- cancel ---
  // Hard 9x9 runs for seconds across its seeds (PROGRESS.md item 4),
  // so the job is definitely still running when the cancel arrives.
  Result g2 = postJson(f, "/api/generate",
                       R"({"difficulty":"hard","size":9,"timeLimitMs":60000})");
  CHECK_EQ(g2.status, 200);
  double jobId2 = parseBody(g2, "generate").find("jobId")->asNumber();
  // The page embeds the running job, so a reload shows the progress bar.
  Result page = test_client::get(f.port(), "/");
  CHECK_EQ(page.status, 200);
  CHECK(page.body.find("\"gen\":{") != std::string::npos);
  CHECK(page.body.find("\"phase\":\"running\"") != std::string::npos);
  Result cancel = postJson(
      f, "/api/generate/cancel",
      R"({"jobId":)" + std::to_string(static_cast<long long>(jobId2)) + "}");
  CHECK_EQ(cancel.status, 200);
  // A different id while the job runs is not found.
  CHECK_EQ(postJson(f, "/api/generate/cancel", R"({"jobId":999999})").status,
           404);
  phase.clear();
  for (int i = 0; i < 200; ++i) {
    Result st = test_client::get(f.port(), "/api/generate/status");
    Value stv = parseBody(st, "status");
    const Value* job = stv.find("job");
    if (job == nullptr) break;
    phase = job->find("phase")->asString();
    if (phase != "running") break;
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
  CHECK_MSG(phase == "cancelled", "cancel phase = " + phase);
  // After cancelling, a new job can start again.
  CHECK_EQ(postJson(f, "/api/generate", R"({"difficulty":"easy","size":4})")
               .status,
           200);
  postJson(f, "/api/generate/cancel", "{}");
}

}  // namespace

int main() {
  tf::currentSuite() = "game api tests";
  {
    Fixture f(19500);
    CHECK_MSG(f.started(), "server should start");
    testNoGameAtStart(f);
    testPuzzleList(f);
    testLoadAndState(f);
    testDigitFlow(f);
    testNotes(f);
    testUndoRedo(f);
    testRestart(f);
    testTimerAdvances(f);
    testPauseStopsTimer(f);
    testHintEndpoint(f);
    testCheckEndpoint(f);
    testRedRunExplains(f);
    testScoreCounters(f);
    testAssistEndpoint(f);
    testTryModeEndpoint(f);
    testImport(f);
    testSolveFill(f);
    testSolveStep(f);
    testAutoNotesEndpoint(f);
    testWinDetection(f);
    testBadRequests(f);
    testGenerate(f);
  }
  testAutosaveRestores();
  // A server without any bundled puzzles must cope too.
  {
    Fixture empty(19600, false);
    CHECK_MSG(empty.started(), "server should start");
    Result list = test_client::get(empty.port(), "/api/puzzles");
    CHECK_EQ(list.status, 200);
    Value v = parseBody(list, "puzzles");
    CHECK(v.find("puzzles")->asArray().empty());
    CHECK_EQ(postJson(empty, "/api/new", R"({"difficulty":"easy"})").status,
             404);
  }
  return tf::summary();
}
