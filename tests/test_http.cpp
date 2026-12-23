// Unit tests for HTTP request parsing and response building.
#include <string>

#include "server/http.h"
#include "test_framework.h"

namespace {

using kakuro::HttpRequest;
using kakuro::HttpResponse;

// The head passed in already ends with CRLF; one more CRLF ends the headers.
std::string wrap(const std::string& head, const std::string& body = "") {
  return head + "\r\n" + body;
}

void testParseGet() {
  HttpRequest req;
  std::string err;
  std::string raw = wrap(
      "GET /style.css?a=1&b=two HTTP/1.1\r\n"
      "Host: 127.0.0.1:8080\r\n"
      "User-Agent: kakuro-test\r\n");
  CHECK_MSG(kakuro::parseHttpRequest(raw, &req, &err), err);
  CHECK_EQ(req.method, std::string("GET"));
  CHECK_EQ(req.target, std::string("/style.css"));
  CHECK_EQ(req.query, std::string("a=1&b=two"));
  CHECK_EQ(req.version, std::string("HTTP/1.1"));
  // Header names are stored lowercase; lookups use lowercase.
  CHECK_EQ(req.header("host"), std::string("127.0.0.1:8080"));
  CHECK_EQ(req.header("user-agent"), std::string("kakuro-test"));
  CHECK_EQ(req.header("missing"), std::string(""));
  CHECK_EQ(req.queryParam("a"), std::string("1"));
  CHECK_EQ(req.queryParam("b"), std::string("two"));
  CHECK_EQ(req.queryParam("missing"), std::string(""));
  CHECK(req.body.empty());
}

void testParsePostWithBody() {
  HttpRequest req;
  std::string err;
  std::string body = R"({"digit": 5})";
  std::string raw = wrap(
      "POST /api/digit HTTP/1.1\r\n"
      "Host: 127.0.0.1:8080\r\n"
      "Content-Type: application/json\r\n"
      "Content-Length: " + std::to_string(body.size()) + "\r\n",
      body);
  CHECK_MSG(kakuro::parseHttpRequest(raw, &req, &err), err);
  CHECK_EQ(req.method, std::string("POST"));
  CHECK_EQ(req.target, std::string("/api/digit"));
  CHECK_EQ(req.body, body);
}

void testParseOtherMethodsAllowed() {
  // The parser accepts any method token; routing decides what is allowed.
  HttpRequest req;
  std::string err;
  CHECK_MSG(kakuro::parseHttpRequest(wrap("PUT / HTTP/1.1\r\n"), &req, &err),
            err);
  CHECK_EQ(req.method, std::string("PUT"));
}

void testParseErrors() {
  HttpRequest req;
  std::string err;
  // Headers not terminated.
  CHECK(!kakuro::parseHttpRequest("GET / HTTP/1.1\r\nHost: x\r\n", &req, &err));
  // Missing target and version.
  CHECK(!kakuro::parseHttpRequest("GARBAGE\r\n\r\n", &req, &err));
  CHECK(!kakuro::parseHttpRequest("GET\r\n\r\n", &req, &err));
  // Header line without a colon.
  CHECK(!kakuro::parseHttpRequest("GET / HTTP/1.1\r\nBrokenHeader\r\n\r\n", &req,
                                  &err));
  // Empty header name.
  CHECK(!kakuro::parseHttpRequest("GET / HTTP/1.1\r\n: value\r\n\r\n", &req,
                                  &err));
  // Absolute-form targets are refused.
  CHECK(!kakuro::parseHttpRequest("GET http://evil.example/ HTTP/1.1\r\n\r\n",
                                  &req, &err));
  CHECK(!err.empty());
}

void testQueryParamEdges() {
  HttpRequest req;
  std::string err;
  CHECK_MSG(kakuro::parseHttpRequest(wrap("GET /p?a HTTP/1.1\r\n"), &req, &err),
            err);
  CHECK_EQ(req.query, std::string("a"));
  CHECK_EQ(req.queryParam("a"), std::string(""));
  CHECK_EQ(req.queryParam(""), std::string(""));
  CHECK_MSG(kakuro::parseHttpRequest(wrap("GET /p HTTP/1.1\r\n"), &req, &err),
            err);
  CHECK(req.query.empty());
  CHECK_EQ(req.queryParam("a"), std::string(""));
}

void testResponseSerialize() {
  HttpResponse r = HttpResponse::json(200, R"({"ok":true})");
  std::string s = r.serialize();
  CHECK_EQ(s.find("HTTP/1.1 200 OK\r\n"), 0u);
  CHECK(s.find("Content-Type: application/json; charset=utf-8\r\n") !=
        std::string::npos);
  CHECK(s.find("Content-Length: 11\r\n") != std::string::npos);
  CHECK(s.find("Connection: close\r\n") != std::string::npos);
  CHECK(s.find("Cache-Control: no-store\r\n") != std::string::npos);
  CHECK(s.find(R"({"ok":true})") != std::string::npos);
}

void testResponseStatusAndTypes() {
  CHECK_EQ(std::string(kakuro::statusText(200)), std::string("OK"));
  CHECK_EQ(std::string(kakuro::statusText(404)), std::string("Not Found"));
  CHECK_EQ(std::string(kakuro::statusText(413)),
           std::string("Payload Too Large"));
  CHECK_EQ(std::string(kakuro::statusText(599)), std::string("Unknown"));

  CHECK_EQ(std::string(kakuro::contentTypeForPath("/index.html")),
           std::string("text/html; charset=utf-8"));
  CHECK_EQ(std::string(kakuro::contentTypeForPath("style.css")),
           std::string("text/css; charset=utf-8"));
  CHECK_EQ(std::string(kakuro::contentTypeForPath("app.js")),
           std::string("text/javascript; charset=utf-8"));
  CHECK_EQ(std::string(kakuro::contentTypeForPath("favicon.svg")),
           std::string("image/svg+xml"));
  CHECK_EQ(std::string(kakuro::contentTypeForPath("noext")),
           std::string("application/octet-stream"));
}

void testTextAndFileHelpers() {
  HttpResponse t = HttpResponse::text(404, "not found\n");
  CHECK(t.status == 404);
  CHECK_EQ(std::string(t.contentType).find("text/plain"), 0u);
  HttpResponse f = HttpResponse::file(200, "image/png", "binary");
  CHECK_EQ(f.contentType, std::string("image/png"));
  CHECK_EQ(f.body, std::string("binary"));
}

}  // namespace

int main() {
  tf::currentSuite() = "http tests";
  RUN_TEST(testParseGet);
  RUN_TEST(testParsePostWithBody);
  RUN_TEST(testParseOtherMethodsAllowed);
  RUN_TEST(testParseErrors);
  RUN_TEST(testQueryParamEdges);
  RUN_TEST(testResponseSerialize);
  RUN_TEST(testResponseStatusAndTypes);
  RUN_TEST(testTextAndFileHelpers);
  return tf::summary();
}
