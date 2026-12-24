#include "server/server.h"

#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cctype>
#include <cstring>
#include <system_error>
#include <fstream>
#include <sstream>

#include "server/json.h"
#include "server/sockets.h"

namespace kakuro {
namespace {

// The fixed list of web files the server may serve. Nothing else is ever
// reachable, and no path from a request is used to build a filesystem path.
const char* staticFileNameFor(const std::string& target) {
  static const std::pair<const char*, const char*> kFiles[] = {
      {"/", "index.html"},
      {"/index.html", "index.html"},
      {"/style.css", "style.css"},
      {"/app.js", "app.js"},
      {"/grid.js", "grid.js"},
      {"/ui.js", "ui.js"},
      {"/favicon.svg", "favicon.svg"},
  };
  for (const auto& entry : kFiles) {
    if (target == entry.first) return entry.second;
  }
  return nullptr;
}

std::string toLowerCopy(std::string s) {
  for (char& c : s) c = static_cast<char>(::tolower(static_cast<unsigned char>(c)));
  return s;
}

// Case-insensitive Content-Length from the raw request, or -1 when absent,
// or -2 when present but invalid.
long contentLengthOf(const std::string& raw) {
  size_t headerEnd = raw.find("\r\n\r\n");
  if (headerEnd == std::string::npos) return -1;
  std::string head = toLowerCopy(raw.substr(0, headerEnd));
  size_t pos = 0;
  while (pos < head.size()) {
    size_t eol = head.find("\r\n", pos);
    std::string line = eol == std::string::npos ? head.substr(pos) : head.substr(pos, eol - pos);
    if (eol == std::string::npos) eol = head.size();
    pos = eol + 2;
    size_t colon = line.find(':');
    if (colon == std::string::npos) continue;
    std::string name = line.substr(0, colon);
    // Trim trailing spaces from the name.
    while (!name.empty() && (name.back() == ' ' || name.back() == '\t')) name.pop_back();
    if (name != "content-length") continue;
    std::string value = line.substr(colon + 1);
    size_t start = value.find_first_not_of(" \t");
    value = start == std::string::npos ? "" : value.substr(start);
    if (value.empty()) return -2;
    for (char c : value) {
      if (c < '0' || c > '9') return -2;
    }
    long v = 0;
    for (char c : value) {
      v = v * 10 + (c - '0');
      if (v > 100 * 1024 * 1024) return -2;  // sanity cap
    }
    return v;  // first value wins
  }
  return -1;
}

std::string jsonError(const std::string& message) {
  json::Value v = json::Value::makeObject();
  v.set("error", json::Value::makeString(message));
  return json::serialize(v);
}

// Embeds the current game state into the page's placeholder script tag so
// the first paint already shows the grid. "</" becomes "<\/", which JSON
// reads back as "/" — the parsed value is unchanged, but the tag can never
// be closed early by the data.
std::string injectGameState(const std::string& html,
                            const std::string& stateJson) {
  const std::string open = "id=\"initial-state\" type=\"application/json\">";
  size_t at = html.find(open);
  if (at == std::string::npos) return html;
  size_t start = at + open.size();
  size_t end = html.find("</script>", start);
  if (end == std::string::npos) return html;
  std::string safe = stateJson;
  for (size_t pos = safe.find("</"); pos != std::string::npos;
       pos = safe.find("</", pos + 2)) {
    safe.replace(pos, 2, "<\\/");
  }
  return html.substr(0, start) + safe + html.substr(end);
}

}  // namespace

Server::~Server() {
  requestStop();
  for (Worker& w : workers_) {
    if (w.th.joinable()) w.th.join();
  }
  workers_.clear();
  workersStored_ = 0;
  closeSocket(listenFd_);
  listenFd_ = -1;
  if (stopPipe_[0] >= 0) ::close(stopPipe_[0]);
  if (stopPipe_[1] >= 0) ::close(stopPipe_[1]);
  stopPipe_[0] = stopPipe_[1] = -1;
}

bool Server::start(const ServerConfig& cfg, std::string* error) {
  cfg_ = cfg;
  api_ = std::make_unique<GameApi>(cfg_.puzzlesDir, cfg_.savePath);
  if (pipe(stopPipe_) != 0) {
    if (error) *error = std::string("pipe failed: ") + std::strerror(errno);
    return false;
  }
  listenFd_ = listenLoopback(cfg_.portStart, cfg_.portEnd, &port_, error);
  if (listenFd_ < 0) {
    ::close(stopPipe_[0]);
    ::close(stopPipe_[1]);
    stopPipe_[0] = stopPipe_[1] = -1;
    return false;
  }
  return true;
}

void Server::requestStop() {
  stopping_ = true;
  if (stopPipe_[1] >= 0) {
    // write() is async-signal-safe; the run loop wakes on the pipe.
    ssize_t ignored = ::write(stopPipe_[1], "s", 1);
    (void)ignored;
  }
}

void Server::run() {
  running_ = true;
  while (running_ && !stopping_) {
    pollfd pfds[2];
    pfds[0] = {listenFd_, POLLIN, 0};
    pfds[1] = {stopPipe_[0], POLLIN, 0};
    int n = ::poll(pfds, 2, 200);
    if (n < 0) {
      if (errno == EINTR) continue;
      break;
    }
    if (pfds[1].revents & POLLIN) break;  // stop requested
    if ((pfds[0].revents & POLLIN) == 0) continue;
    int cfd = ::accept(listenFd_, nullptr, nullptr);
    if (cfd < 0) {
      if (errno != EINTR && errno != EAGAIN) break;
      continue;
    }
    // Reap the workers that finished since the last connection. A finished
    // std::thread stays joinable until someone joins it, so testing
    // joinable() alone would never clean anything up; the worker sets its
    // done flag as the very last thing it does.
    for (auto it = workers_.begin(); it != workers_.end();) {
      if (it->done == nullptr || it->done->load()) {
        if (it->th.joinable()) it->th.join();
        it = workers_.erase(it);
      } else {
        ++it;
      }
    }
    // Serve this connection on its own thread. If the OS refuses the
    // thread, drop this connection and keep serving the others.
    auto done = std::make_shared<std::atomic<bool>>(false);
    try {
      workers_.push_back(Worker{});
    } catch (const std::bad_alloc&) {
      closeSocket(cfd);
      continue;
    }
    Worker& slot = workers_.back();
    slot.done = done;
    try {
      slot.th = std::thread([this, cfd, done] {
        handleConnection(cfd);
        done->store(true);  // last action; the accept loop joins on this
      });
    } catch (const std::system_error&) {
      slot.done.reset();  // the reaper removes the empty slot next round
      closeSocket(cfd);
    }
    workersStored_ = workers_.size();
  }
  running_ = false;
  for (Worker& w : workers_) {
    if (w.th.joinable()) w.th.join();
  }
  workers_.clear();
  workersStored_ = 0;
}

void Server::handleConnection(int fd) {
  setRecvTimeout(fd, cfg_.recvTimeoutMs);
  setSendTimeout(fd, 5000);
  try {
    std::string raw;
    char buf[4096];
    bool headersDone = false;
    while (!headersDone) {
      if (raw.size() > kMaxHeaderBytes) {
        sendAll(fd, HttpResponse::text(413, "request headers too large\n").serialize());
        closeSocket(fd);
        return;
      }
      ssize_t n = ::recv(fd, buf, sizeof(buf), 0);
      if (n < 0) {
        closeSocket(fd);  // timeout or error
        return;
      }
      if (n == 0) {
        closeSocket(fd);  // peer closed before headers were complete
        return;
      }
      raw.append(buf, static_cast<size_t>(n));
      if (raw.find("\r\n\r\n") != std::string::npos) headersDone = true;
    }

    std::string lowerHead = toLowerCopy(raw.substr(0, raw.find("\r\n\r\n")));
    if (lowerHead.find("transfer-encoding:") != std::string::npos) {
      sendAll(fd, HttpResponse::text(400, "chunked bodies are not supported\n").serialize());
      closeSocket(fd);
      return;
    }

    HttpRequest req;
    std::string parseError;
    if (!parseHttpRequest(raw, &req, &parseError)) {
      sendAll(fd, HttpResponse::json(400, jsonError(parseError)).serialize());
      closeSocket(fd);
      return;
    }

    long declared = contentLengthOf(raw);
    if (declared == -2) {
      sendAll(fd, HttpResponse::json(400, jsonError("invalid Content-Length")).serialize());
      closeSocket(fd);
      return;
    }
    if (declared > static_cast<long>(kMaxBodyBytes)) {
      sendAll(fd, HttpResponse::json(413, jsonError("request body too large")).serialize());
      closeSocket(fd);
      return;
    }
    size_t want = declared > 0 ? static_cast<size_t>(declared) : 0;
    while (req.body.size() < want) {
      ssize_t n = ::recv(fd, buf, sizeof(buf), 0);
      if (n <= 0) break;  // timeout/close: proceed with what arrived
      req.body.append(buf, static_cast<size_t>(n));
      if (req.body.size() > kMaxBodyBytes) {
        sendAll(fd, HttpResponse::json(413, jsonError("request body too large")).serialize());
        closeSocket(fd);
        return;
      }
    }

    HttpResponse resp = route(req);
    sendAll(fd, resp.serialize());
  } catch (...) {
    // The server never crashes on bad input; best effort only.
  }
  closeSocket(fd);
}

HttpResponse Server::route(const HttpRequest& req) {
  // Host must be exactly this server's address.
  std::string portStr = std::to_string(port_);
  std::string host = req.header("host");
  if (host != "127.0.0.1:" + portStr && host != "localhost:" + portStr) {
    return HttpResponse::json(403, jsonError("forbidden host"));
  }
  // State-changing requests must not come from another website.
  if (req.method == "POST") {
    std::string origin = req.header("origin");
    if (!origin.empty() && origin != "http://127.0.0.1:" + portStr &&
        origin != "http://localhost:" + portStr) {
      return HttpResponse::json(403, jsonError("forbidden origin"));
    }
  }
  if (req.target == "/api" || req.target.rfind("/api/", 0) == 0) {
    return serveApi(req);
  }
  if (req.method != "GET") {
    return HttpResponse::json(405, jsonError("method not allowed"));
  }
  return serveStatic(req);
}

HttpResponse Server::serveStatic(const HttpRequest& req) {
  const char* fileName = staticFileNameFor(req.target);
  if (fileName == nullptr) {
    return HttpResponse::text(404, "not found\n");
  }
  std::string body;
  std::ifstream in(cfg_.webDir + "/" + fileName, std::ios::binary);
  if (!in) {
    return HttpResponse::text(404, "not found\n");
  }
  std::ostringstream buf;
  buf << in.rdbuf();
  body = buf.str();
  if (std::string(fileName) == "index.html") {
    body = injectGameState(body, api_->pageData());
  }
  return HttpResponse::file(200, contentTypeForPath(fileName), std::move(body));
}

HttpResponse Server::serveApi(const HttpRequest& req) {
  return api_->handle(req);
}

}  // namespace kakuro