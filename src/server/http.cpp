#include "server/http.h"

#include <cctype>
#include <sstream>

namespace kakuro {

std::string HttpRequest::header(const std::string& lcName) const {
  for (const auto& kv : headers) {
    if (kv.first == lcName) return kv.second;
  }
  return "";
}

std::string HttpRequest::queryParam(const std::string& name) const {
  if (query.empty()) return "";
  size_t pos = 0;
  while (pos < query.size()) {
    size_t amp = query.find('&', pos);
    std::string pair = query.substr(pos, amp == std::string::npos ? std::string::npos : amp - pos);
    size_t eq = pair.find('=');
    std::string key = eq == std::string::npos ? pair : pair.substr(0, eq);
    std::string value = eq == std::string::npos ? "" : pair.substr(eq + 1);
    if (key == name) return value;
    if (amp == std::string::npos) break;
    pos = amp + 1;
  }
  return "";
}

namespace {

std::string trim(const std::string& s) {
  size_t b = s.find_first_not_of(" \t");
  if (b == std::string::npos) return "";
  size_t e = s.find_last_not_of(" \t");
  return s.substr(b, e - b + 1);
}

std::string toLower(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

}  // namespace

bool parseHttpRequest(const std::string& raw, HttpRequest* req, std::string* error) {
  auto fail = [error](const std::string& msg) {
    if (error) *error = msg;
    return false;
  };

  // Start from a clean slate: the same struct may be reused across parses.
  *req = HttpRequest{};

  size_t headerEnd = raw.find("\r\n\r\n");
  if (headerEnd == std::string::npos) return fail("request headers not terminated");
  std::string head = raw.substr(0, headerEnd);
  req->body = raw.substr(headerEnd + 4);

  // Request line: METHOD SP TARGET SP VERSION
  size_t lineEnd = head.find("\r\n");
  std::string line = lineEnd == std::string::npos ? head : head.substr(0, lineEnd);
  std::istringstream ls(line);
  if (!(ls >> req->method >> req->target >> req->version)) {
    return fail("malformed request line");
  }
  // Any method token is accepted here; the router decides (405 for
  // non-GET on static paths, per-endpoint checks for the API).
  // Split target into path and query.
  size_t q = req->target.find('?');
  if (q != std::string::npos) {
    req->query = req->target.substr(q + 1);
    req->target = req->target.substr(0, q);
  }
  // Absolute-form URIs (proxy style) are not accepted.
  if (req->target.rfind("http://", 0) == 0 || req->target.rfind("https://", 0) == 0) {
    return fail("absolute-form target not allowed");
  }

  // Headers.
  size_t pos = (lineEnd == std::string::npos) ? head.size() : lineEnd + 2;
  while (pos < head.size()) {
    size_t eol = head.find("\r\n", pos);
    std::string hline = eol == std::string::npos ? head.substr(pos) : head.substr(pos, eol - pos);
    if (eol == std::string::npos) eol = head.size();
    pos = eol + 2;
    if (hline.empty()) continue;
    size_t colon = hline.find(':');
    if (colon == std::string::npos) return fail("malformed header line");
    std::string name = toLower(trim(hline.substr(0, colon)));
    std::string value = trim(hline.substr(colon + 1));
    if (name.empty()) return fail("empty header name");
    req->headers.emplace_back(name, value);
  }
  return true;
}

HttpResponse HttpResponse::json(int status, const std::string& jsonBody) {
  HttpResponse r;
  r.status = status;
  r.contentType = "application/json; charset=utf-8";
  r.body = jsonBody;
  return r;
}

HttpResponse HttpResponse::text(int status, std::string body) {
  HttpResponse r;
  r.status = status;
  r.contentType = "text/plain; charset=utf-8";
  r.body = std::move(body);
  return r;
}

HttpResponse HttpResponse::file(int status, std::string type, std::string body) {
  HttpResponse r;
  r.status = status;
  r.contentType = std::move(type);
  r.body = std::move(body);
  return r;
}

std::string HttpResponse::serialize() const {
  std::ostringstream out;
  out << "HTTP/1.1 " << status << " " << statusText(status) << "\r\n";
  out << "Content-Type: " << contentType << "\r\n";
  out << "Content-Length: " << body.size() << "\r\n";
  out << "Connection: close\r\n";
  // Nothing sensitive is stored; keep caches from sticking around.
  out << "Cache-Control: no-store\r\n";
  out << "\r\n";
  out << body;
  return out.str();
}

const char* statusText(int status) {
  switch (status) {
    case 200: return "OK";
    case 400: return "Bad Request";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 413: return "Payload Too Large";
    case 500: return "Internal Server Error";
    case 501: return "Not Implemented";
    case 503: return "Service Unavailable";
    default: return "Unknown";
  }
}

const char* contentTypeForPath(const std::string& path) {
  size_t dot = path.rfind('.');
  if (dot == std::string::npos) return "application/octet-stream";
  std::string ext = path.substr(dot);
  if (ext == ".html" || ext == ".htm") return "text/html; charset=utf-8";
  if (ext == ".css") return "text/css; charset=utf-8";
  if (ext == ".js") return "text/javascript; charset=utf-8";
  if (ext == ".svg") return "image/svg+xml";
  if (ext == ".json") return "application/json; charset=utf-8";
  if (ext == ".png") return "image/png";
  if (ext == ".ico") return "image/x-icon";
  return "application/octet-stream";
}

}  // namespace kakuro