#include "server/game_api.h"

#include <algorithm>

#include "server/api_support.h"

namespace kakuro {

// The generation endpoints (table in DESIGN.md): one job at a time, the
// worker thread never blocks HTTP threads, and the job can be cancelled.
// Inside the overall deadline the worker retries seeds until a puzzle of
// the wanted difficulty appears; the finished puzzle becomes the current
// game right away.

HttpResponse GameApi::handleGenerate(const json::Value& body) {
  const json::Value* diff = body.find("difficulty");
  if (diff == nullptr || diff->type != json::Type::String) {
    return jsonReply(400, errorJson("missing field \"difficulty\""));
  }
  const std::string want = diff->asString();
  if (!isDifficulty(want)) {
    return jsonReply(400, errorJson("difficulty must be easy, medium or hard"));
  }
  int size = 0;
  std::string err;
  if (body.find("size") != nullptr) {
    if (!getIntField(body, "size", &size, &err)) {
      return jsonReply(400, errorJson(err));
    }
    if (size < kMinGenSize || size > kMaxGenSize) {
      return jsonReply(400,
                       errorJson("size must be between " +
                                 std::to_string(kMinGenSize) + " and " +
                                 std::to_string(kMaxGenSize)));
    }
  } else {
    // Default to the largest grid that still delivers the difficulty.
    size = maxFeasibleSize(difficultyFromName(want));
  }
  // A grid larger than the difficulty's feasible maximum can never
  // deliver the target rating; say so now instead of starting a job
  // that would only burn seeds (generator.cpp, item 4).
  const int maxSize = maxFeasibleSize(difficultyFromName(want));
  if (size > maxSize) {
    return jsonReply(
        400,
        errorJson(std::string(want) + " puzzles fit grids up to " +
                  std::to_string(maxSize) + "x" + std::to_string(maxSize) +
                  "; pick a smaller grid or another difficulty"));
  }
  unsigned int seed = 0;
  if (body.find("seed") != nullptr) {
    int raw = 0;
    if (!getIntField(body, "seed", &raw, &err) || raw < 0) {
      return jsonReply(400, errorJson("seed must be a non-negative integer"));
    }
    seed = static_cast<unsigned int>(raw);
  }
  long long timeLimitMs = 12000;
  if (body.find("timeLimitMs") != nullptr) {
    int limit = 0;
    if (!getIntField(body, "timeLimitMs", &limit, &err)) {
      return jsonReply(400, errorJson(err));
    }
    timeLimitMs = std::clamp<long long>(limit, 1000, 60000);
  }

  unsigned long long id = 0;
  {
    std::lock_guard<std::mutex> lock(genMu_);
    if (gen_.phase == "running") {
      json::Value out = errorJson("a generation job is already running");
      out.set("jobId", num(static_cast<double>(gen_.id)));
      return jsonReply(409, out);
    }
    gen_ = GenJob{};
    gen_.phase = "running";
    gen_.id = nextGenId_++;
    gen_.size = size;
    gen_.difficulty = want;
    id = gen_.id;
  }
  genCancel_.store(false);
  // The previous worker has finished its bookkeeping by now (it releases
  // mu_ before reporting), so joining it here cannot block on this thread.
  if (genWorker_.joinable()) genWorker_.join();
  genWorker_ = std::thread(&GameApi::runGenerateJob, this, id, size,
                           difficultyFromName(want), seed, timeLimitMs);

  json::Value out = json::Value::makeObject();
  out.set("ok", yes(true));
  out.set("jobId", num(static_cast<double>(id)));
  out.set("job", genJobValue());
  return jsonReply(200, out);
}

HttpResponse GameApi::handleGenerateCancel(const json::Value& body) {
  unsigned long long want = 0;
  const json::Value* idField = body.find("jobId");
  if (idField != nullptr) {
    if (idField->type != json::Type::Number) {
      return jsonReply(400, errorJson("jobId must be a number"));
    }
    want = static_cast<unsigned long long>(idField->asNumber());
  }
  std::lock_guard<std::mutex> lock(genMu_);
  if (gen_.phase != "running" || (want != 0 && want != gen_.id)) {
    return jsonReply(404, errorJson("no generation job is running"));
  }
  genCancel_.store(true);
  json::Value out = json::Value::makeObject();
  out.set("ok", yes(true));
  out.set("jobId", num(static_cast<double>(gen_.id)));
  out.set("phase", str("cancelling"));
  return jsonReply(200, out);
}

HttpResponse GameApi::handleGenerateStatus() {
  json::Value out = json::Value::makeObject();
  out.set("ok", yes(true));
  out.set("job", genJobValue());
  return jsonReply(200, out);
}

json::Value GameApi::genJobValue() const {
  std::lock_guard<std::mutex> lock(genMu_);
  json::Value v = json::Value::makeObject();
  v.set("jobId", num(static_cast<double>(gen_.id)));
  v.set("phase", str(gen_.phase));
  v.set("size", num(static_cast<double>(gen_.size)));
  v.set("difficulty", str(gen_.difficulty));
  v.set("seedsTried", num(static_cast<double>(gen_.seedsTried)));
  v.set("attempts", num(static_cast<double>(gen_.attempts)));
  if (!gen_.error.empty()) v.set("error", str(gen_.error));
  return v;
}

void GameApi::runGenerateJob(unsigned long long id, int size,
                             DifficultyLevel target, unsigned int baseSeed,
                             long long timeLimitMs) {
  const auto t0 = std::chrono::steady_clock::now();
  unsigned int seed = baseSeed;
  GenerateOutcome out;
  bool cancelled = false;
  bool ok = false;
  while (!genCancel_.load()) {
    long long elapsed =
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - t0)
            .count();
    long long remaining = timeLimitMs - elapsed;
    if (remaining <= 0) break;
    GenerateOptions opts;
    opts.size = size;
    opts.target = target;
    opts.seed = seed;
    opts.timeLimitMs = std::min<long long>(remaining, 4000);
    out = generatePuzzle(opts, &genCancel_);
    {
      std::lock_guard<std::mutex> lock(genMu_);
      gen_.seedsTried++;
      gen_.attempts += out.attempts;
    }
    if (out.cancelled || genCancel_.load()) {
      cancelled = true;
      break;
    }
    if (out.ok) {
      ok = true;
      break;
    }
    seed++;  // the same job keeps trying with the next seed
  }

  if (ok) {
    // The finished puzzle becomes the current game right away.
    std::lock_guard<std::mutex> lock(mu_);
    game_ = GameState(std::move(out.puzzle));
    // The play settings (item 6) carry over to the new puzzle.
    game_->setAssistMode(assistMode_);
    game_->setTryMode(trySetting_);
    currentId_ = "generated/" + std::to_string(id);
    currentDifficulty_ = difficultyName(target);
    lastTick_ = std::chrono::steady_clock::now();
    persistLocked();  // autosave the brand-new game too
  }
  {
    std::lock_guard<std::mutex> lock(genMu_);
    if (cancelled) {
      gen_.phase = "cancelled";
    } else if (ok) {
      gen_.phase = "done";
    } else {
      gen_.phase = "failed";
      gen_.error = "no " + gen_.difficulty + " puzzle found in time";
    }
  }
}

}  // namespace kakuro
