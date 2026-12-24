// Kakuro: the entry point. Finds the web and puzzles directories no matter
// which folder the program is started from, starts the local server and
// opens the browser.

#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#include "server/server.h"

namespace {

kakuro::Server* g_server = nullptr;

void handleSignal(int) {
  if (g_server != nullptr) g_server->requestStop();
}

// Directory of the running executable (Linux: /proc/self/exe).
std::string exeDir() {
  char buf[4096];
  ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
  if (n <= 0) return ".";
  buf[n] = '\0';
  std::string path(buf);
  size_t slash = path.find_last_of('/');
  return slash == std::string::npos ? "." : path.substr(0, slash);
}

std::string envOrEmpty(const char* name) {
  const char* v = std::getenv(name);
  return v != nullptr ? std::string(v) : std::string();
}

bool isDirectory(const std::string& path) {
  struct stat info {};
  return ::stat(path.c_str(), &info) == 0 && S_ISDIR(info.st_mode);
}

// Finds a directory by name, checking (in order): the command line, the
// environment, the working directory, the executable's directory, the
// parent of the executable's directory, and the install share directory.
// The web directory must also contain index.html; the puzzles directory
// only needs to exist (its contents are filled in by the generator).
std::string findDir(const std::string& name, const std::string& fromArgs,
                    const char* envName) {
  std::string candidates[] = {
      fromArgs,
      envOrEmpty(envName),
      "./" + name,
      exeDir() + "/" + name,
      exeDir() + "/../" + name,
      exeDir() + "/../share/kakuro/" + name,
  };
  for (const std::string& candidate : candidates) {
    if (candidate.empty()) continue;
    if (!isDirectory(candidate)) continue;
    if (name == "web") {
      std::ifstream probe(candidate + "/index.html");
      if (!probe.good()) continue;
    }
    return candidate;
  }
  return "";
}

}  // namespace

int main(int argc, char** argv) {
  std::string webArg;
  std::string puzzlesArg;
  bool noBrowser = false;
  for (int i = 1; i < argc; ++i) {
    std::string arg = argv[i];
    if (arg == "--web" && i + 1 < argc) {
      webArg = argv[++i];
    } else if (arg == "--puzzles" && i + 1 < argc) {
      puzzlesArg = argv[++i];
    } else if (arg == "--no-browser") {
      noBrowser = true;
    } else if (arg == "--help") {
      std::cout << "usage: kakuro [--web DIR] [--puzzles DIR] [--no-browser]\n";
      return 0;
    } else {
      std::cerr << "unknown argument: " << arg << "\n";
      return 2;
    }
  }

  std::string webDir = findDir("web", webArg, "KAKURO_WEB");
  std::string puzzlesDir = findDir("puzzles", puzzlesArg, "KAKURO_PUZZLES");
  if (webDir.empty()) {
    std::cerr << "cannot find the web directory (tried --web, KAKURO_WEB, "
                 "./web, next to the executable and its parent)\n";
    return 1;
  }
  if (puzzlesDir.empty()) {
    std::cerr << "cannot find the puzzles directory (tried --puzzles, "
                 "KAKURO_PUZZLES, ./puzzles, next to the executable and its "
                 "parent)\n";
    return 1;
  }

  kakuro::ServerConfig cfg;
  cfg.webDir = webDir;
  cfg.puzzlesDir = puzzlesDir;
  // Autosave lives next to the puzzles directory (save.kakuro, gitignored).
  cfg.savePath =
      (std::filesystem::absolute(puzzlesDir).parent_path() / "save.kakuro")
          .string();

  kakuro::Server server;
  g_server = &server;
  std::string error;
  if (!server.start(cfg, &error)) {
    std::cerr << "cannot start the server: " << error << "\n";
    return 1;
  }

  std::cout << "Kakuro server running at http://127.0.0.1:" << server.port()
            << "\n";
  if (server.port() != 8080) {
    std::cout << "(port 8080 was busy, so the next free port was used)\n";
  }
  std::cout << "Press Ctrl+C to quit.\n";

  std::signal(SIGINT, handleSignal);
  std::signal(SIGTERM, handleSignal);
  std::signal(SIGPIPE, SIG_IGN);

  if (!noBrowser) {
    // Best effort — and best effort must never block: on some desktops
    // xdg-open waits for the browser to quit, and waiting here would mean
    // the server never serves at all. So fork a detached child that drops
    // the listening socket (the port must not live on in the browser) and
    // execs the opener; SIG_IGN reaps the child when it exits.
    std::signal(SIGCHLD, SIG_IGN);
    std::string cmd = "xdg-open \"http://127.0.0.1:" + std::to_string(server.port()) +
                      "\" >/dev/null 2>&1";
    pid_t pid = ::fork();
    if (pid == 0) {
      ::setsid();  // the opener and the browser outlive our terminal
      int fd = server.listenFd();
      if (fd >= 0) ::close(fd);
      ::execl("/bin/sh", "sh", "-c", cmd.c_str(), static_cast<char*>(nullptr));
      ::_exit(127);
    }
  }

  server.run();
  g_server = nullptr;
  std::cout << "Stopped.\n";
  return 0;
}