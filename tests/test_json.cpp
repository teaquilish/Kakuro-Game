// Tests for the small JSON reader/writer.
#include <string>

#include "server/json.h"
#include "test_framework.h"

using kakuro::json::Type;
using kakuro::json::Value;

namespace {

void testParseObjectAndScalars() {
  std::string err;
  Value v;
  std::string text = R"({"name": "kakuro", "n": 42, "ok": true, "x": null, "f": 1.5})";
  CHECK_MSG(kakuro::json::parse(text, &v, &err), err);
  CHECK(v.type == Type::Object);
  CHECK_EQ(v.find("name")->asString(), std::string("kakuro"));
  CHECK_EQ(v.find("n")->asInt(), 42);
  CHECK(v.find("ok")->asBool());
  CHECK(v.find("x")->type == Type::Null);
  CHECK_EQ(v.find("f")->asNumber(), 1.5);
  CHECK(v.find("missing") == nullptr);
  // Wrong type falls back to the default.
  CHECK_EQ(v.find("name")->asInt(7), 7);
}

void testParseArrayAndNesting() {
  std::string err;
  Value v;
  CHECK_MSG(kakuro::json::parse(R"({"a": [1, [2, 3], {"b": "c"}]})", &v, &err), err);
  const Value* a = v.find("a");
  CHECK(a != nullptr);
  if (!a) return;
  CHECK_EQ(a->asArray().size(), 3u);
  CHECK_EQ(a->asArray()[0].asInt(), 1);
  CHECK_EQ(a->asArray()[1].asArray()[1].asInt(), 3);
  CHECK_EQ(a->asArray()[2].find("b")->asString(), std::string("c"));
}

void testParseEscapes() {
  std::string err;
  Value v;
  CHECK_MSG(kakuro::json::parse(R"({"s": "q\"\\/\n\t\u0041\u6721"})", &v, &err), err);
  std::string s = v.find("s")->asString();
  // JSON decodes to: q, ", \, /, newline, tab, A, U+6721 as UTF-8 (E6 A1 A1).
  std::string expected = std::string("q") + "\"" + "\\" + "/" + "\n" + "\t" + "A" +
                         "\xe6\x9c\xa1";
  CHECK_EQ(s, expected);
}

void testParseErrors() {
  std::string err;
  Value v;
  CHECK(!kakuro::json::parse("", &v, &err));
  CHECK(!kakuro::json::parse("{", &v, &err));
  CHECK(!kakuro::json::parse("{\"a\"", &v, &err));
  CHECK(!kakuro::json::parse("{\"a\": }", &v, &err));
  CHECK(!kakuro::json::parse("[1,]", &v, &err));
  CHECK(!kakuro::json::parse("[1 2]", &v, &err));
  CHECK(!kakuro::json::parse("tru", &v, &err));
  CHECK(!kakuro::json::parse("\"unterminated", &v, &err));
  CHECK(!kakuro::json::parse("01", &v, &err));
  CHECK(!kakuro::json::parse("{\"a\":1} trailing", &v, &err));
  // Deeply nested input must not crash.
  std::string deep(200, '[');
  deep += std::string(200, ']');
  CHECK(!kakuro::json::parse(deep, &v, &err));
  CHECK(!err.empty());
}

void testSerializeRoundTrip() {
  Value v = Value::makeObject();
  v.set("s", Value::makeString("hello \"world\"\n\t\u0001"));
  v.set("i", Value::makeNumber(7));
  v.set("neg", Value::makeNumber(-3));
  v.set("b", Value::makeBool(false));
  Value arr = Value::makeArray();
  arr.push(Value::makeNumber(1));
  arr.push(Value::makeNull());
  v.set("a", arr);
  std::string text = kakuro::json::serialize(v);
  std::string err;
  Value back;
  CHECK_MSG(kakuro::json::parse(text, &back, &err), err);
  CHECK_EQ(back.find("s")->asString(), std::string("hello \"world\"\n\t\x01"));
  CHECK_EQ(back.find("i")->asInt(), 7);
  CHECK_EQ(back.find("neg")->asInt(), -3);
  CHECK(!back.find("b")->asBool(true));
  CHECK(back.find("a")->asArray()[1].type == Type::Null);
}

void testSerializeNumberFormats() {
  CHECK_EQ(kakuro::json::serialize(Value::makeNumber(42)), std::string("42"));
  CHECK_EQ(kakuro::json::serialize(Value::makeNumber(-7)), std::string("-7"));
  CHECK_EQ(kakuro::json::serialize(Value::makeNumber(0)), std::string("0"));
  // Integers stay integers; fractions use shortest round-trip form.
  std::string frac = kakuro::json::serialize(Value::makeNumber(1.5));
  std::string err;
  Value v;
  CHECK_MSG(kakuro::json::parse(frac, &v, &err), err);
  CHECK_EQ(v.asNumber(), 1.5);
}

void testSetReplacesMember() {
  Value v = Value::makeObject();
  v.set("a", Value::makeNumber(1));
  v.set("a", Value::makeNumber(2));
  CHECK_EQ(v.asObject().size(), 1u);
  CHECK_EQ(v.find("a")->asInt(), 2);
}

}  // namespace

int main() {
  tf::currentSuite() = "json tests";
  RUN_TEST(testParseObjectAndScalars);
  RUN_TEST(testParseArrayAndNesting);
  RUN_TEST(testParseEscapes);
  RUN_TEST(testParseErrors);
  RUN_TEST(testSerializeRoundTrip);
  RUN_TEST(testSerializeNumberFormats);
  RUN_TEST(testSetReplacesMember);
  return tf::summary();
}