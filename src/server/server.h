#pragma once
// The local game server: HTTP/1.1 on 127.0.0.1 only, one thread per
// connection, fixed list of web files, strict Host/Origin checks, size
// and time limits. Game endpoints live in game_api.cpp and hang off
// Server::serveApi.

#include <atomic>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "server/game_api.h"
#include "server/http.h"

namespace kakuro {

struct ServerConfig {
  std::string webDir;
  std::string puzzlesDir;
  std::string savePath;  // autosave file; empty disables autosave
  uint16_t portStart = 8080;
  uint16_t portEnd = 8090;
  int recvTimeoutMs = 5000;
};

class Server {
 public:
  static constexpr size_t kMaxHeaderBytes = 8192;
  static constexpr size_t kMaxBodyBytes = 65536;

  Server() = default;
  ~Server();
  Server(const Server&) = delete;
  Server& operator=(const Server&) = delete;

  // Binds 127.0.0.1 and tries ports [portStart..portEnd]. Does not start
  // serving yet; call run().
  bool start(const ServerConfig& cfg, std::string* error);
  void run();          // blocking accept loop until requestStop()
  void requestStop();  // safe to call from a signal handler
  void stop() { requestStop(); }

  uint16_t port() const { return port_; }
  const ServerConfig& config() const { return cfg_; }
  // The listening socket; a spawned child (the browser opener) closes it
  // so the port is not kept alive by a process we did not start.
  int listenFd() const { return listenFd_; }
  // Connection workers currently stored. The accept loop joins and erases
  // finished ones, so this stays small under load; tests watch it.
  size_t workerCount() const { return workersStored_.load(); }
  // Set by the signal handler path; generators check it to abort early.
  const std::atomic<bool>& stopping() const { return stopping_; }
  // The game endpoints; valid after start().
  GameApi& api() { return *api_; }

 private:
  void handleConnection(int fd);
  HttpResponse route(const HttpRequest& req);
  HttpResponse serveStatic(const HttpRequest& req);
  HttpResponse serveApi(const HttpRequest& req);

  ServerConfig cfg_;
  std::unique_ptr<GameApi> api_;
  int listenFd_ = -1;
  int stopPipe_[2] = {-1, -1};
  uint16_t port_ = 0;
  std::atomic<bool> running_{false};
  std::atomic<bool> stopping_{false};
  // Connection workers. Each worker sets done as its very last action;
  // the accept loop joins and erases those, so finished threads (and
  // their stacks) never pile up.
  struct Worker {
    std::thread th;
    std::shared_ptr<std::atomic<bool>> done;  // null while the slot is empty
  };
  std::vector<Worker> workers_;  // touched only by the accept loop thread
  std::atomic<size_t> workersStored_{0};  // mirror of workers_.size()
};

}  // namespace kakuro