#include "server/sockets.h"

#include <arpa/inet.h>
#include <cstring>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>

namespace kakuro {
namespace {

bool bindOne(int port, int* fdOut, std::string* error) {
  int fd = ::socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) {
    if (error) *error = std::strerror(errno);
    return false;
  }
  int one = 1;
  ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));

  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(static_cast<uint16_t>(port));
  // Loopback only: 127.0.0.1.
  addr.sin_addr.s_addr = htonl(0x7F000001);

  if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
    ::close(fd);
    return false;  // port busy (or privileged); try the next one
  }
  if (::listen(fd, 16) != 0) {
    ::close(fd);
    if (error) *error = std::strerror(errno);
    return false;
  }
  if (port == 0) {
    // Ask the OS which port it picked.
    sockaddr_in chosen{};
    socklen_t len = sizeof(chosen);
    if (::getsockname(fd, reinterpret_cast<sockaddr*>(&chosen), &len) != 0) {
      ::close(fd);
      if (error) *error = std::strerror(errno);
      return false;
    }
    port = ntohs(chosen.sin_port);
  }
  *fdOut = fd;
  return true;
}

}  // namespace

int listenLoopback(uint16_t portStart, uint16_t portEnd, uint16_t* portOut,
                   std::string* error) {
  if (portStart == 0) {
    int fd = -1;
    if (!bindOne(0, &fd, error)) return -1;
    if (portOut) {
      sockaddr_in addr{};
      socklen_t len = sizeof(addr);
      getsockname(fd, reinterpret_cast<sockaddr*>(&addr), &len);
      *portOut = ntohs(addr.sin_port);
    }
    return fd;
  }
  for (uint16_t port = portStart; port <= portEnd; ++port) {
    int fd = -1;
    if (bindOne(port, &fd, nullptr)) {
      if (portOut) *portOut = port;
      return fd;
    }
  }
  if (error) {
    *error = "no free port in range " + std::to_string(portStart) + "-" +
             std::to_string(portEnd);
  }
  return -1;
}

bool setRecvTimeout(int fd, int ms) {
  timeval tv{};
  tv.tv_sec = ms / 1000;
  tv.tv_usec = static_cast<long>((ms % 1000) * 1000);
  return ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) == 0;
}

bool setSendTimeout(int fd, int ms) {
  timeval tv{};
  tv.tv_sec = ms / 1000;
  tv.tv_usec = static_cast<long>((ms % 1000) * 1000);
  return ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv)) == 0;
}

bool sendAll(int fd, const std::string& data) {
  size_t sent = 0;
  while (sent < data.size()) {
    ssize_t n = ::send(fd, data.data() + sent, data.size() - sent, MSG_NOSIGNAL);
    if (n <= 0) return false;
    sent += static_cast<size_t>(n);
  }
  return true;
}

void closeSocket(int fd) {
  if (fd >= 0) ::close(fd);
}

int connectLoopback(uint16_t port, std::string* error) {
  int fd = ::socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) {
    if (error) *error = std::strerror(errno);
    return -1;
  }
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(port);
  addr.sin_addr.s_addr = htonl(0x7F000001);
  if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
    ::close(fd);
    if (error) *error = std::strerror(errno);
    return -1;
  }
  return fd;
}

}  // namespace kakuro