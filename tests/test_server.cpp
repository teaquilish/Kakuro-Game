// End-to-end tests for the local game server: real sockets, real requests,
// including broken and hostile ones. The server must survive all of them.
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <future>
#include <string>
#include <thread>
#include <vector>

#include "server/server.h"
#include "server/sockets.h"
#include "test_framework.h"

namespace {

using kakuro::Server;
using kakuro::ServerConfig;

// --- test fixture: server + temp web dir ------------------------------------

std::string makeTempDir() {
  char tmpl[] = "/tmp/kakuro_srv_test_XXXXXX";
  char* p = ::mkdtemp(tmpl);
  return p != nullptr ? std::string(p) : std::string();
}

void writeText(const std::string& path, const std::string& content) {
  std::ofstream out(path, std::ios::binary);
  out << content;
}

class TestServer {
 public:
  explicit TestServer(uint16_t base) {
    dir_ = makeTempDir();
    writeText(dir_ + "/index.html", "<!doctype html><title>kakuro test</title>");
    writeText(dir_ + "/style.css", "body { margin: 0 }");
    cfg_.webDir = dir_;
    cfg_.puzzlesDir = dir_;
    cfg_.portStart = base;
    cfg_.portEnd = static_cast<uint16_t>(base + 10);
    std::string err;
    started_ = server_.start(cfg_, &err);
    if (!started_) std::cerr << "server start failed: " << err << "\n";
    future_ = std::async(std::launch::async, [this] { server_.run(); });
  }

  ~TestServer() {
    server_.requestStop();
    if (future_.valid()) future_.wait();
    const char* files[] = {"index.html", "style.css"};
    for (const char* f : files) {
      ::unlink((dir_ + "/" + f).c_str());
    }
    if (!dir_.empty()) ::rmdir(dir_.c_str());
  }

  TestServer(const TestServer&) = delete;
  TestServer& operator=(const TestServer&) = delete;

  bool started() const { return started_; }
  uint16_t port() const { return server_.port(); }
  size_t workerCount() const { return server_.workerCount(); }
  void stop() { server_.requestStop(); }
  bool stoppedWithin(int ms) {
    return future_.wait_for(std::chrono::milliseconds(ms)) ==
           std::future_status::ready;
  }

 private:
  std::string dir_;
  ServerConfig cfg_;
  Server server_;
  std::future<void> future_;
  bool started_ = false;
};

// --- tiny HTTP client --------------------------------------------------------

struct ClientResult {
  int status = 0;  // 0 means: no valid response received
  std::string raw;
  std::string body;
};

int parseStatus(const std::string& raw) {
  if (raw.size() < 13 || raw.compare(0, 9, "HTTP/1.1 ") != 0) return 0;
  return std::atoi(raw.c_str() + 9);
}

ClientResult request(uint16_t port, const std::string& rawReq) {
  ClientResult out;
  std::string err;
  int fd = kakuro::connectLoopback(port, &err);
  if (fd < 0) {
    out.raw = "connect failed: " + err;
    return out;
  }
  kakuro::setRecvTimeout(fd, 5000);
  if (!kakuro::sendAll(fd, rawReq)) {
    kakuro::closeSocket(fd);
    out.raw = "send failed";
    return out;
  }
  char buf[4096];
  ssize_t n;
  while ((n = ::recv(fd, buf, sizeof(buf), 0)) > 0) {
    out.raw.append(buf, static_cast<size_t>(n));
  }
  kakuro::closeSocket(fd);
  out.status = parseStatus(out.raw);
  size_t sep = out.raw.find("\r\n\r\n");
  if (sep != std::string::npos) out.body = out.raw.substr(sep + 4);
  return out;
}

std::string hostLine(uint16_t port) {
  return "Host: 127.0.0.1:" + std::to_string(port) + "\r\n";
}

std::string getReq(uint16_t port, const std::string& target) {
  return "GET " + target + " HTTP/1.1\r\n" + hostLine(port) + "\r\n";
}

// --- tests -------------------------------------------------------------------

void testServesFixedFiles(TestServer& srv) {
  uint16_t p = srv.port();
  ClientResult r = request(p, getReq(p, "/"));
  CHECK_EQ(r.status, 200);
  CHECK(r.body.find("kakuro test") != std::string::npos);
  CHECK(r.raw.find("Content-Type: text/html; charset=utf-8") !=
        std::string::npos);

  CHECK_EQ(request(p, getReq(p, "/index.html")).status, 200);
  ClientResult css = request(p, getReq(p, "/style.css"));
  CHECK_EQ(css.status, 200);
  CHECK(css.raw.find("Content-Type: text/css") != std::string::npos);

  // Paths outside the fixed list are never served, including traversal
  // attempts: the request path is only compared against the fixed list.
  CHECK_EQ(request(p, getReq(p, "/nope")).status, 404);
  CHECK_EQ(request(p, getReq(p, "/../index.html")).status, 404);
  CHECK_EQ(request(p, getReq(p, "/style.css/../index.html")).status, 404);
  CHECK_EQ(request(p, getReq(p, "/api/nothing")).status, 404);
}

void testHostChecks(TestServer& srv) {
  uint16_t p = srv.port();
  // Wrong host: refused.
  ClientResult evil = request(p, "GET / HTTP/1.1\r\nHost: evil.example\r\n\r\n");
  CHECK_EQ(evil.status, 403);
  // Missing host: refused.
  CHECK_EQ(request(p, "GET / HTTP/1.1\r\n\r\n").status, 403);
  // The server's own host names: accepted.
  ClientResult own = request(p, "GET / HTTP/1.1\r\nHost: 127.0.0.1:" +
                                    std::to_string(p) + "\r\n\r\n");
  CHECK_EQ(own.status, 200);
  ClientResult local =
      request(p, "GET / HTTP/1.1\r\nHost: localhost:" + std::to_string(p) +
                     "\r\n\r\n");
  CHECK_EQ(local.status, 200);
}

void testOriginChecks(TestServer& srv) {
  uint16_t p = srv.port();
  std::string goodOrigin = "Origin: http://127.0.0.1:" + std::to_string(p) + "\r\n";
  std::string evilOrigin = "Origin: http://evil.example\r\n";

  // State-changing request from another site: refused.
  ClientResult cross =
      request(p, "POST /api/digit HTTP/1.1\r\n" + hostLine(p) + evilOrigin +
                     "\r\n");
  CHECK_EQ(cross.status, 403);
  // ... also on a static path.
  CHECK_EQ(request(p, "POST /index.html HTTP/1.1\r\n" + hostLine(p) +
                       evilOrigin + "\r\n")
               .status,
           403);
  // Same-origin POST: not refused for origin reasons (endpoint missing in
  // this phase is fine; 403 is not).
  ClientResult same = request(p, "POST /api/digit HTTP/1.1\r\n" + hostLine(p) +
                                     goodOrigin + "\r\n");
  CHECK(same.status != 403);
  // GETs are not origin-checked (nothing is changed).
  ClientResult get = request(p, "GET / HTTP/1.1\r\n" + hostLine(p) +
                                    evilOrigin + "\r\n");
  CHECK_EQ(get.status, 200);
}

void testMethodHandling(TestServer& srv) {
  uint16_t p = srv.port();
  // POST to a static path: 405, not 400 or a crash.
  CHECK_EQ(request(p, "POST /index.html HTTP/1.1\r\n" + hostLine(p) + "\r\n")
               .status,
           405);
  CHECK_EQ(request(p, "PUT / HTTP/1.1\r\n" + hostLine(p) + "\r\n").status, 405);
  CHECK_EQ(request(p, "DELETE /style.css HTTP/1.1\r\n" + hostLine(p) + "\r\n")
               .status,
           405);
}

void testBrokenRequests(TestServer& srv) {
  uint16_t p = srv.port();
  // Garbage request line.
  CHECK_EQ(request(p, "GARBAGE\r\n\r\n").status, 400);
  CHECK_EQ(request(p, "GET\r\n\r\n").status, 400);
  // Header line without a colon.
  CHECK_EQ(request(p, "GET / HTTP/1.1\r\nBroken\r\n\r\n").status, 400);
  // Chunked bodies are not supported.
  CHECK_EQ(request(p, "POST /api/x HTTP/1.1\r\n" + hostLine(p) +
                          "Transfer-Encoding: chunked\r\n\r\n0\r\n\r\n")
               .status,
           400);
  // Invalid Content-Length.
  CHECK_EQ(request(p, "POST /api/x HTTP/1.1\r\n" + hostLine(p) +
                          "Content-Length: abc\r\n\r\n")
               .status,
           400);
  // Declared body larger than the limit: 413 without reading the body.
  CHECK_EQ(request(p, "POST /api/x HTTP/1.1\r\n" + hostLine(p) +
                          "Content-Length: 999999\r\n\r\n")
               .status,
           413);
  // Headers larger than the limit: 413.
  CHECK_EQ(request(p, std::string(9000, 'A')).status, 413);
  // The server is still healthy afterwards.
  CHECK_EQ(request(p, getReq(p, "/")).status, 200);
}

void testPortFallback() {
  // Occupy the first port of the range ourselves.
  std::string err;
  uint16_t occupied = 0;
  int blocker = kakuro::listenLoopback(19300, 19300, &occupied, &err);
  CHECK_MSG(blocker >= 0, err);
  if (blocker < 0) return;
  CHECK_EQ(occupied, 19300);

  TestServer srv(19300);
  CHECK_MSG(srv.started(), "server should start on the next free port");
  CHECK_EQ(srv.port(), 19301);
  ClientResult r = request(srv.port(), getReq(srv.port(), "/"));
  CHECK_EQ(r.status, 200);

  kakuro::closeSocket(blocker);
}

void testConcurrentRequests(TestServer& srv) {
  uint16_t p = srv.port();
  std::vector<std::future<int>> futures;
  for (int i = 0; i < 5; ++i) {
    futures.push_back(std::async(std::launch::async, [p] {
      return request(p, getReq(p, "/")).status;
    }));
  }
  for (std::future<int>& f : futures) {
    CHECK_EQ(f.get(), 200);
  }
}

// The page polls the state every second, so connections arrive in an
// endless stream. Stored workers must stay bounded: a finished thread is
// joinable until joined, so "clean up when not joinable" leaks one stack
// per request forever.
void testWorkerReaping(TestServer& srv) {
  uint16_t p = srv.port();
  int served = 0;
  for (int i = 0; i < 1500; ++i) {
    ClientResult r = request(p, getReq(p, "/style.css"));
    if (r.status == 200) ++served;
  }
  CHECK_MSG(served == 1500,
            "only " + std::to_string(served) + " of 1500 requests answered");
  // Workers finish milliseconds after answering; give the accept loop a
  // moment to reap them, then insist the count is small again.
  size_t workers = srv.workerCount();
  for (int i = 0; i < 150 && workers > 8; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    workers = srv.workerCount();
  }
  CHECK_MSG(workers <= 8, "stored workers grew to " + std::to_string(workers) +
             " after 1500 requests");
}

void testStopIsPrompt() {
  TestServer srv(19400);
  CHECK_MSG(srv.started(), "server should start");
  srv.stop();
  CHECK_MSG(srv.stoppedWithin(2000), "run() should return after requestStop");
}

}  // namespace

int main() {
  tf::currentSuite() = "server tests";
  {
    TestServer srv(19100);
    CHECK_MSG(srv.started(), "server should start");
    testServesFixedFiles(srv);
    testHostChecks(srv);
    testOriginChecks(srv);
    testMethodHandling(srv);
    testBrokenRequests(srv);
    testConcurrentRequests(srv);
    testWorkerReaping(srv);
  }
  testPortFallback();
  testStopIsPrompt();
  return tf::summary();
}
