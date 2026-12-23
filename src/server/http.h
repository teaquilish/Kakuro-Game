#pragma once
// HTTP/1.1 request parsing and response building for the local game
// server. One request per connection (Connection: close), plain and
// defensive: malformed input produces an error, never a crash.

#include <string>
#include <utility>
#include <vector>

namespace kakuro {

struct HttpRequest {
  std::string method;
  std::string target;  // path part only
  std::string query;   // query string without '?', empty when absent
  std::string version;
  std::vector<std::pair<std::string, std::string>> headers;  // keys lowercase
  std::string body;

  // First value of a header (keys are case-insensitive, stored lowercase).
  std::string header(const std::string& lcName) const;
  // Query parameter value, or "" when absent.
  std::string queryParam(const std::string& name) const;
};

// Parses a complete request (headers + body already read). Returns false
// with *error set on malformed input.
bool parseHttpRequest(const std::string& raw, HttpRequest* req, std::string* error);

struct HttpResponse {
  int status = 200;
  std::string contentType = "text/plain; charset=utf-8";
  std::string body;

  static HttpResponse json(int status, const std::string& jsonBody);
  static HttpResponse text(int status, std::string body);
  static HttpResponse file(int status, std::string type, std::string body);

  // Full HTTP/1.1 response with Content-Length and Connection: close.
  std::string serialize() const;
};

const char* statusText(int status);
// Content type by file extension of a fixed web file name.
const char* contentTypeForPath(const std::string& path);

}  // namespace kakuro