# Kakuro

A complete Kakuro puzzle game that runs entirely on your own machine: a
C++20 engine (board, rules, solver, logic hints, generator) and a small
local web server that serves one page. No third-party libraries, no
network access, no accounts — build it and play offline.

![A game in progress in the light theme](screenshots/light.png)

<details>
<summary>Dark theme and phone</summary>

![The same game in the dark theme](screenshots/dark.png)

<img src="screenshots/phone-start.png" width="300" alt="Start screen on a phone"> <img src="screenshots/phone-game.png" width="300" alt="A game on a phone">

</details>

## Quick start

    ./start.sh

That is the one entry point: it builds the game (incrementally, so later
runs are instant) and starts the server, which opens your browser. The
manual two-step build is still there, see [Build](#build).

## The rules (short version)

Fill the white cells with digits 1..9 so that every run (a horizontal or
vertical stretch of white cells behind a clue) adds up to its clue, and no
digit appears twice in the same run. Clues are triangles: **blue** (top right)
is the sum of the run across, **orange** (bottom left) the sum of the run
down. The runs of the selected cell and the runs panel use the same two
colours. The bundled puzzles all have exactly one solution.

## Play

Start the server and open the printed address (it opens a browser itself
unless you pass `--no-browser`):

    ./build/kakuro --web web --puzzles puzzles

- **First visit**: the start screen shows the rule in one picture. Pick
  Easy, Medium or Hard, choose a bundled puzzle, or import your own.
- **Mouse / touch**: click a cell, type with the keyboard or tap the
  on-screen number pad. The runs panel explains each run in plain words
  ("These 3 cells must add up to 20. These groups still fit:"), lists every
  digit combination and strikes out the ones that no longer fit, and counts
  the groups that still fit for a human ("All 4 groups still fit", "Only
  one group fits — that is your move").
- **Keyboard**: `1`..`9` enter digits, arrows move the selection,
  `Backspace` clears, `N` toggles pencil notes, `H` asks for a hint,
  `Ctrl+Z` / `Ctrl+Y` undo and redo, `Esc` closes the win card.
- **Helpers**: hint in three levels (where to look → why → the digit),
  position check (still solvable? dead end? which cells?), solve /
  step-by-step solve with plain-language explanations, automatic pencil
  notes. Messages name cells relative to their clue ("the cell right of
  the 20", "the cell below the 20") instead of raw coordinates, and Step
  by step keeps the More menu open while you step. A red run explains
  itself in the runs panel; hints and mistakes are counted and shown in
  the win message.
- **Settings** (the sliders button in the top bar): theme, what happens
  after you type a digit (Classic, Notes, or Lazy — Lazy fills the
  digits that are now forced, and one undo reverts them all), and Try
  mode, where typed digits are guesses (dashed underline) that *Keep*
  or *Discard* decides the fate of. The two play settings are
  remembered between games.
- **New puzzles**: the *New puzzle* window lists the bundled puzzles and
  generates brand-new ones of the difficulty you choose — sizes from 4×4
  up to what that difficulty can deliver (easy 6×6, medium 7×7, hard 9×9) —
  with visible progress and a cancel button while it generates.
- **Import**: *More → Import puzzle…* plays a puzzle of your own: the
  window shows the text format, reports the parser's error when the
  text is unreadable, and how many solutions fit (none / one /
  multiple) before anything is loaded.
- **Print**: the *Print* button prints the current puzzle clean (no
  digits) for offline play.

The timer is server-driven and pauses while the tab is hidden; the game
in progress is autosaved to `save.kakuro` next to the puzzles directory
and restored on the next start.

## Build

Tested on Linux with GCC 16.2.1, CMake 4.5.2 and Make; any C++20 compiler
and CMake ≥ 3.20 should work. The only external dependency the build
touches is the operating system's own thread library (`find_package(Threads)`).

    cmake -S . -B build
    cmake --build build -j
    ./build/kakuro --web web --puzzles puzzles

The server listens on 127.0.0.1 only; if 8080 is busy it tries the next
ports up to 8090 and prints the address it used.

Run the tests with:

    ctest --test-dir build

(13 suites: parser, rules, solver, assist, game state, logic, helpers,
json, http, server, game api, generator, bundled puzzles.)

## Puzzle file format

One puzzle per file, plain text, lines of tokens separated by spaces:

- `#` — a black cell;
- `.` — a white (playable) cell;
- `D\A` — a clue cell: `D` is the down clue, `A` the across clue (either
  may be omitted, e.g. `4\` or `3`); both are decimal numbers ≥ 1 without
  leading zeros when present;
- `;` starts a comment that runs to the end of the line.

Rules: the grid is at most 32×32; a white cell never sits in row 0 or
column 0 (a clue must precede every run); every run has 2..9 cells; each
clue matches the sum of its run's solution. Example (the 3×3 test puzzle,
unique solution):

    # 4\ 3\
    \3 . .
    \4 . .

## Regenerating the bundled puzzles

`puzzles/` holds 15 puzzles (5 easy, 5 medium, 5 hard), all produced by
the built-in generator — nothing copied from books or websites. The
offline tool rebuilds them into any directory (it never overwrites an
existing file and verifies each puzzle parses with exactly one solution):

    ./build/bundle_puzzles <puzzles-dir>

## Development notes

- `src/core` is a standalone library: it knows nothing about the server.
- `src/server` contains the JSON reader/writer, sockets, HTTP, the game
  API and the generation job; `web/` is the page (no framework, no CDN).
- `PROGRESS.md` records what was built step by step; `DESIGN.md` the
  layout and API contract; `SPEC.md` the original task specification.

## License

MIT — see [LICENSE](LICENSE).