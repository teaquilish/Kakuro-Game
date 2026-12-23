#pragma once
// A small JSON reader and writer, written from scratch for this project.
// Covers what the game needs: objects, arrays, strings, numbers, bools,
// null. The parser is defensive: depth-limited, never throws.

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace kakuro {
namespace json {

enum class Type : uint8_t { Null, Bool, Number, String, Array, Object };

class Value {
 public:
  Type type = Type::Null;
  bool b = false;
  double num = 0.0;
  std::string str;
  std::vector<Value> arr;
  std::vector<std::pair<std::string, Value>> members;  // insertion order

  Value() = default;

  static Value makeNull() { return Value{}; }
  static Value makeBool(bool v) {
    Value x;
    x.type = Type::Bool;
    x.b = v;
    return x;
  }
  static Value makeNumber(double v) {
    Value x;
    x.type = Type::Number;
    x.num = v;
    return x;
  }
  static Value makeString(std::string v) {
    Value x;
    x.type = Type::String;
    x.str = std::move(v);
    return x;
  }
  static Value makeArray() {
    Value x;
    x.type = Type::Array;
    return x;
  }
  static Value makeObject() {
    Value x;
    x.type = Type::Object;
    return x;
  }

  void push(Value v);                        // append to array
  void set(const std::string& key, Value v); // set object member (replace)
  const Value* find(const std::string& key) const;

  // Typed getters; a wrong type yields the default instead of throwing.
  bool asBool(bool def = false) const;
  double asNumber(double def = 0.0) const;
  int asInt(int def = 0) const;
  std::string asString(const std::string& def = "") const;
  const std::vector<Value>& asArray() const { return arr; }
  const std::vector<std::pair<std::string, Value>>& asObject() const {
    return members;
  }

 private:
  Value(Type t) { type = t; }
};

// Parses one JSON value. Leading/trailing whitespace is allowed; trailing
// garbage after the value is an error. Returns false and fills *error on
// invalid input. Maximum nesting depth is 64.
bool parse(const std::string& text, Value* out, std::string* error);

// Serializes a value compactly.
std::string serialize(const Value& v);

// Escapes a string for JSON (quotes, backslash, control characters).
std::string escape(const std::string& s);

}  // namespace json
}  // namespace kakuro