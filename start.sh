#!/bin/sh
# The one entry point: builds the game (incrementally, so repeated runs
# are fast) and starts the server, which opens your browser.
#
#   ./start.sh          build and play
#   ./start.sh --help   shows what the server prints
#
# Needs only: a C++20 compiler, CMake >= 3.20, git-ignored build folder.
set -e
cd "$(dirname "$0")"

cmake -S . -B build
cmake --build build -j

exec ./build/kakuro --web web --puzzles puzzles "$@"
