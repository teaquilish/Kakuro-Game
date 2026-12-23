#pragma once
// A tiny HTTP client shared by the server-side tests: sends one raw
// request to 127.0.0.1 and reads the whole response (the server closes
// the connection after answering).

#include <sys/socket.h>
#include <unistd.h>

#include <cstdlib>
#include <string>

#include "server/sockets.h"

namespace test_client {

struct Result {
  int status = 0;  // 0 means: no valid response received
  std::string raw;
  std::string body;
};

inline int parseStatus(const std::string& raw) {
  if (raw.size() < 13 || raw.compare(0, 9, "HTTP/1.1 ") != 0) return 0;
  return std::atoi(raw.c_str() + 9);
}

inline Result send(uint16_t port, const std::string& rawRequest) {
  Result out;
  std::string err;
  int fd = kakuro::connectLoopback(port, &err);
  if (fd < 0) {
    out.raw = "connect failed: " + err;
    return out;
  }
  kakuro::setRecvTimeout(fd, 5000);
  if (!kakuro::sendAll(fd, rawRequest)) {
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

inline std::string hostLine(uint16_t port) {
  return "Host: 127.0.0.1:" + std::to_string(port) + "\r\n";
}

inline Result get(uint16_t port, const std::string& target) {
  return send(port, "GET " + target + " HTTP/1.1\r\n" + hostLine(port) + "\r\n");
}

// POST with a JSON body and a same-origin Origin header.
inline Result post(uint16_t port, const std::string& target,
                   const std::string& jsonBody) {
  std::string req = "POST " + target + " HTTP/1.1\r\n" + hostLine(port) +
                    "Origin: http://127.0.0.1:" + std::to_string(port) +
                    "\r\nContent-Type: application/json\r\n" +
                    "Content-Length: " + std::to_string(jsonBody.size()) +
                    "\r\n\r\n" + jsonBody;
  return send(port, req);
}

}  // namespace test_client
