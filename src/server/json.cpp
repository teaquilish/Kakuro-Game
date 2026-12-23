#include "server/json.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace kakuro {
namespace json {
namespace {

constexpr int kMaxDepth = 64;

void pushUtf8(std::string* out, uint32_t cp) {
  if (cp <= 0x7F) {
    out->push_back(static_cast<char>(cp));
  } else if (cp <= 0x7FF) {
    out->push_back(static_cast<char>(0xC0 | (cp >> 6)));
    out->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else if (cp <= 0xFFFF) {
    out->push_back(static_cast<char>(0xE0 | (cp >> 12)));
    out->push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else {
    out->push_back(static_cast<char>(0xF0 | (cp >> 18)));
    out->push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
    out->push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  }
}

class Parser {
 public:
  Parser(const std::string& text) : s_(text) {}

  bool parseValue(Value* out) {
    if (!skipWs()) return false;
    if (depth_ >= kMaxDepth) {
      return fail("nesting too deep");
    }
    if (pos_ >= s_.size()) return fail("unexpected end of input");
    char c = s_[pos_];
    switch (c) {
      case '{': return parseObject(out);
      case '[': return parseArray(out);
      case '"': {
        std::string str;
        if (!parseString(&str)) return false;
        out->type = Type::String;
        out->str = std::move(str);
        return true;
      }
      case 't':
        if (consumeLiteral("true")) {
          out->type = Type::Bool;
          out->b = true;
          return true;
        }
        return fail("invalid literal");
      case 'f':
        if (consumeLiteral("false")) {
          out->type = Type::Bool;
          out->b = false;
          return true;
        }
        return fail("invalid literal");
      case 'n':
        if (consumeLiteral("null")) {
          out->type = Type::Null;
          return true;
        }
        return fail("invalid literal");
      default:
        if (c == '-' || (c >= '0' && c <= '9')) return parseNumber(out);
        return fail(std::string("unexpected character '") + c + "'");
    }
  }

  bool atEnd() {
    if (!skipWs()) return false;
    return pos_ >= s_.size();
  }

  // Used by parse() below (same translation unit).
  std::string* error_ = nullptr;
  size_t pos_ = 0;

  bool skipWs() {
    while (pos_ < s_.size()) {
      char c = s_[pos_];
      if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
        ++pos_;
      } else {
        return true;
      }
    }
    return true;
  }

 private:
  bool fail(const std::string& msg) {
    if (!error_) *error_ = msg + " at offset " + std::to_string(pos_);
    return false;
  }

  bool consumeLiteral(const char* lit) {
    size_t n = 0;
    while (lit[n]) ++n;
    if (s_.compare(pos_, n, lit) != 0) return false;
    pos_ += n;
    return true;
  }

  bool parseNumber(Value* out) {
    size_t start = pos_;
    if (pos_ < s_.size() && s_[pos_] == '-') ++pos_;
    size_t digitsStart = pos_;
    while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
    if (pos_ == digitsStart) return fail("invalid number");
    // Strict JSON: no leading zeros such as "01".
    if (s_[digitsStart] == '0' && pos_ > digitsStart + 1) {
      return fail("invalid number (leading zero)");
    }
    if (pos_ < s_.size() && s_[pos_] == '.') {
      ++pos_;
      size_t fracStart = pos_;
      while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
      if (pos_ == fracStart) return fail("invalid number fraction");
    }
    if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
      ++pos_;
      if (pos_ < s_.size() && (s_[pos_] == '+' || s_[pos_] == '-')) ++pos_;
      size_t expStart = pos_;
      while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
      if (pos_ == expStart) return fail("invalid number exponent");
    }
    std::string numStr = s_.substr(start, pos_ - start);
    errno = 0;
    double v = std::strtod(numStr.c_str(), nullptr);
    if (errno == ERANGE && v != 0) return fail("number out of range");
    out->type = Type::Number;
    out->num = v;
    return true;
  }

  bool parseString(std::string* out) {
    ++pos_;  // opening quote
    std::string result;
    while (true) {
      if (pos_ >= s_.size()) return fail("unterminated string");
      char c = s_[pos_++];
      if (c == '"') break;
      if (c == '\\') {
        if (pos_ >= s_.size()) return fail("unterminated escape");
        char e = s_[pos_++];
        switch (e) {
          case '"': result.push_back('"'); break;
          case '\\': result.push_back('\\'); break;
          case '/': result.push_back('/'); break;
          case 'b': result.push_back('\b'); break;
          case 'f': result.push_back('\f'); break;
          case 'n': result.push_back('\n'); break;
          case 'r': result.push_back('\r'); break;
          case 't': result.push_back('\t'); break;
          case 'u': {
            if (pos_ + 4 > s_.size()) return fail("truncated \\u escape");
            uint32_t cp = 0;
            for (int i = 0; i < 4; ++i) {
              char h = s_[pos_ + i];
              cp <<= 4;
              if (h >= '0' && h <= '9') {
                cp |= static_cast<uint32_t>(h - '0');
              } else if (h >= 'a' && h <= 'f') {
                cp |= static_cast<uint32_t>(h - 'a' + 10);
              } else if (h >= 'A' && h <= 'F') {
                cp |= static_cast<uint32_t>(h - 'A' + 10);
              } else {
                return fail("invalid \\u escape");
              }
            }
            pos_ += 4;
            // Combine a surrogate pair when present.
            if (cp >= 0xD800 && cp <= 0xDBFF && pos_ + 6 <= s_.size() &&
                s_[pos_] == '\\' && s_[pos_ + 1] == 'u') {
              uint32_t lo = 0;
              bool ok = true;
              for (int i = 0; i < 4; ++i) {
                char h = s_[pos_ + 2 + i];
                lo <<= 4;
                if (h >= '0' && h <= '9') {
                  lo |= static_cast<uint32_t>(h - '0');
                } else if (h >= 'a' && h <= 'f') {
                  lo |= static_cast<uint32_t>(h - 'a' + 10);
                } else if (h >= 'A' && h <= 'F') {
                  lo |= static_cast<uint32_t>(h - 'A' + 10);
                } else {
                  ok = false;
                  break;
                }
              }
              if (ok && lo >= 0xDC00 && lo <= 0xDFFF) {
                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                pos_ += 6;
              }
            }
            pushUtf8(&result, cp);
            break;
          }
          default: return fail("invalid escape character");
        }
      } else if (static_cast<unsigned char>(c) < 0x20) {
        return fail("control character in string");
      } else {
        result.push_back(c);
      }
    }
    *out = std::move(result);
    return true;
  }

  bool parseArray(Value* out) {
    ++pos_;  // '['
    ++depth_;
    out->type = Type::Array;
    if (!skipWs()) { --depth_; return false; }
    if (pos_ < s_.size() && s_[pos_] == ']') {
      ++pos_;
      --depth_;
      return true;
    }
    while (true) {
      Value item;
      if (!parseValue(&item)) { --depth_; return false; }
      out->arr.push_back(std::move(item));
      if (!skipWs()) { --depth_; return false; }
      if (pos_ >= s_.size()) return fail("unterminated array");
      if (s_[pos_] == ',') {
        ++pos_;
        continue;
      }
      if (s_[pos_] == ']') {
        ++pos_;
        --depth_;
        return true;
      }
      return fail("expected ',' or ']' in array");
    }
  }

  bool parseObject(Value* out) {
    ++pos_;  // '{'
    ++depth_;
    out->type = Type::Object;
    if (!skipWs()) { --depth_; return false; }
    if (pos_ < s_.size() && s_[pos_] == '}') {
      ++pos_;
      --depth_;
      return true;
    }
    while (true) {
      if (!skipWs()) { --depth_; return false; }
      if (pos_ >= s_.size() || s_[pos_] != '"') return fail("expected string key");
      std::string key;
      if (!parseString(&key)) { --depth_; return false; }
      if (!skipWs()) { --depth_; return false; }
      if (pos_ >= s_.size() || s_[pos_] != ':') return fail("expected ':' after key");
      ++pos_;
      Value value;
      if (!parseValue(&value)) { --depth_; return false; }
      out->set(key, std::move(value));
      if (!skipWs()) { --depth_; return false; }
      if (pos_ >= s_.size()) return fail("unterminated object");
      if (s_[pos_] == ',') {
        ++pos_;
        continue;
      }
      if (s_[pos_] == '}') {
        ++pos_;
        --depth_;
        return true;
      }
      return fail("expected ',' or '}' in object");
    }
  }

  const std::string& s_;
  int depth_ = 0;
};

}  // namespace

void Value::push(Value v) {
  if (type != Type::Array) type = Type::Array;
  arr.push_back(std::move(v));
}

void Value::set(const std::string& key, Value v) {
  if (type != Type::Object) {
    type = Type::Object;
    members.clear();
  }
  for (auto& kv : members) {
    if (kv.first == key) {
      kv.second = std::move(v);
      return;
    }
  }
  members.emplace_back(key, std::move(v));
}

const Value* Value::find(const std::string& key) const {
  if (type != Type::Object) return nullptr;
  for (const auto& kv : members) {
    if (kv.first == key) return &kv.second;
  }
  return nullptr;
}

bool Value::asBool(bool def) const {
  return type == Type::Bool ? b : def;
}

double Value::asNumber(double def) const {
  return type == Type::Number ? num : def;
}

int Value::asInt(int def) const {
  if (type != Type::Number) return def;
  if (num != num) return def;  // NaN
  return static_cast<int>(num);
}

std::string Value::asString(const std::string& def) const {
  return type == Type::String ? str : def;
}

bool parse(const std::string& text, Value* out, std::string* error) {
  Parser parser(text);
  parser.error_ = error;
  Value value;
  if (!parser.parseValue(&value)) return false;
  if (!parser.skipWs() || parser.pos_ != text.size()) {
    if (error) *error = "trailing characters after JSON value";
    return false;
  }
  *out = std::move(value);
  return true;
}

std::string escape(const std::string& s) {
  std::string out;
  out.reserve(s.size() + 8);
  for (unsigned char c : s) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\b': out += "\\b"; break;
      case '\f': out += "\\f"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          char buf[8];
          std::snprintf(buf, sizeof(buf), "\\u%04x", c);
          out += buf;
        } else {
          out.push_back(static_cast<char>(c));
        }
    }
  }
  return out;
}

std::string serialize(const Value& v) {
  std::ostringstream out;
  switch (v.type) {
    case Type::Null:
      out << "null";
      break;
    case Type::Bool:
      out << (v.b ? "true" : "false");
      break;
    case Type::Number: {
      double d = v.num;
      if (d == static_cast<long long>(d) && std::fabs(d) < 1e15) {
        out << static_cast<long long>(d);
      } else {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.17g", d);
        out << buf;
      }
      break;
    }
    case Type::String:
      out << "\"" << escape(v.str) << "\"";
      break;
    case Type::Array:
      out << "[";
      for (size_t i = 0; i < v.arr.size(); ++i) {
        if (i) out << ",";
        out << serialize(v.arr[i]);
      }
      out << "]";
      break;
    case Type::Object:
      out << "{";
      for (size_t i = 0; i < v.members.size(); ++i) {
        if (i) out << ",";
        out << "\"" << escape(v.members[i].first) << "\":" << serialize(v.members[i].second);
      }
      out << "}";
      break;
  }
  return out.str();
}

}  // namespace json
}  // namespace kakuro