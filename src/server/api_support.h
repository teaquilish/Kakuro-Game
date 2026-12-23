#pragma once
// Small helpers shared by the game API implementation files (game_api.cpp
// and game_api_generate.cpp). Header-only so both files see the same
// definitions without an anonymous-namespace copy.

#include <string>
#include <vector>

#include "core/generator.h"
#include "server/http.h"
#include "server/json.h"

namespace kakuro {

inline json::Value num(double v) { return json::Value::makeNumber(v); }
inline json::Value yes(bool v) { return json::Value::makeBool(v); }
inline json::Value str(const std::string& v) {
  return json::Value::makeString(v);
}

inline json::Value intArray(const std::vector<int>& values) {
  json::Value arr = json::Value::makeArray();
  for (int v : values) arr.push(json::Value::makeNumber(v));
  return arr;
}

inline json::Value errorJson(const std::string& message) {
  json::Value v = json::Value::makeObject();
  v.set("ok", yes(false));
  v.set("error", str(message));
  return v;
}

inline HttpResponse jsonReply(int status, const json::Value& v) {
  return HttpResponse::json(status, json::serialize(v));
}

// Required integer field; rejects missing, non-number and fractional values.
inline bool getIntField(const json::Value& body, const std::string& key,
                        int* out, std::string* err) {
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

inline bool isDifficulty(const std::string& s) {
  return s == "easy" || s == "medium" || s == "hard";
}

inline DifficultyLevel difficultyFromName(const std::string& name) {
  if (name == "easy") return DifficultyLevel::Easy;
  if (name == "medium") return DifficultyLevel::Medium;
  return DifficultyLevel::Hard;
}

}  // namespace kakuro