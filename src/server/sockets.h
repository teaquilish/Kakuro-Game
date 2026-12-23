#pragma once
// Minimal POSIX socket helpers for the local web server.
// Written from scratch for this project; Linux/macOS sockets only.

#include <cstdint>
#include <string>

namespace kakuro {

// Binds to 127.0.0.1 only (never 0.0.0.0) and tries ports in
// [portStart, portEnd] inclusive; port 0 asks the OS for any free port.
// Returns the listening fd or -1, and stores the port actually used.
int listenLoopback(uint16_t portStart, uint16_t portEnd, uint16_t* portOut,
                   std::string* error);

bool setRecvTimeout(int fd, int ms);
bool setSendTimeout(int fd, int ms);

// Sends the whole string; false on error or timeout.
bool sendAll(int fd, const std::string& data);

void closeSocket(int fd);

// Connects to 127.0.0.1:port (used by the tests and the browser check).
// Returns the fd or -1.
int connectLoopback(uint16_t port, std::string* error);

}  // namespace kakuro