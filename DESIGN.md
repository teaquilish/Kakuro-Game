# DESIGN — Kakuro

One page. The C++ engine decides everything; the page only displays and sends actions.

## Screen layout

```
+--------------------------------------------------------------+
|  header: title | difficulty/menu | theme | timer | status    |
+--------------------------------+-----------------------------+
|                                |  side panel                 |
|        grid (SVG-ish CSS)      |  - runs of selected cell:   |
|        clue cells with         |    sums, lengths, live     |
|        diagonal + two sums     |    combination list with   |
|        selection ring, run     |    impossible ones struck  |
|        highlight, red flags,   |  - hint / explanation log  |
|        notes as 3x3 mini grid  |  - buttons: Hint, Check,   |
|                                |    Solve, Auto notes, New  |
+--------------------------------+-----------------------------+
|  on-screen number pad (always on touch / small screens)      |
+--------------------------------------------------------------+
```

- Grid cells are fixed-size divs; the whole board scales with `min(vw, vh)` so it
  fits any window, including phones. Below ~720px the side panel moves under the
  grid and the number pad is always visible.
- Black cells: CSS diagonal, down sum bottom-left, across sum top-right.
- Selected cell: ring. Its across/down runs: tinted background. Rule violations:
  red digits (server flags cells; the page never computes rules).
- Light and dark themes via `prefers-color-scheme` plus a manual toggle.

## Controls

Click or arrows to select; 1–9 enter; Backspace/Delete clear; N toggles notes mode;
H hint; Ctrl+Z undo; Ctrl+Y (or Ctrl+Shift+Z) redo; Esc closes dialogs; Enter on
the number pad behaves like the keyboard. Everything reachable by keyboard alone.

## Helper features (all engine-side, all undoable except Check)

- **Hint (H)** — three levels the player picks: 1) point at the area to look at,
  2) explain the reasoning in plain language, 3) fill the digit. Built on the
  logic engine. If the current position contains a mistake, the hint says so
  instead of building on it.
- **Check position** — answers "still solvable", "dead end" or "could not tell
  in time" using the solver on entered digits only (notes ignored). On a dead
  end the player can ask for more: first the area, then the cells that block
  completion (found by removing entered digits one at a time and re-solving).
- **Solve** — confirmation dialog, then fills the grid as one undoable move.
  Does not count as a win; wrong player digits are marked. Step-by-step mode
  explains each move with the logic engine (falls back to "the solution needs
  deeper reasoning here" when no human technique applies).
- **Auto notes** — fills candidate digits for empty cells, keeps them updated.
  Never overwrites the player's own notes without asking (the page confirms
  first, then sends `overwrite: true`).
- **Assist (Classic/Notes/Lazy)** and **Try mode** — settings window. Lazy
  fills, after a digit the player typed, the cells that are now forced (one
  candidate left in the cell's runs); the fills join the same move, so one
  undo reverts them all; they never chain and never touch the hidden
  solution. Notes shows the still-fitting digits as pencil notes instead.
  Try mode makes typed digits guesses (dashed underline) that Keep/Discard
  decide the fate of; Check works inside it, Hint and Solve wait for the
  guesses. Both settings live on the server, so they are remembered
  between games and survive a reload.
- **Import** — paste a puzzle as text (the window shows the format and an
  example). The parser's own error is shown when the text is unreadable;
  otherwise the window reports how many solutions fit (none / one /
  multiple, or "unknown" when the search hits its node cap). A puzzle with
  no solution is never loaded; the imported puzzle becomes the current
  game ("Your puzzle") and is autosaved like any other.

## Game requests (all JSON over HTTP on 127.0.0.1)

| Request | Purpose |
|---|---|
| `GET /api/state` | full game state: board, notes, flags, timer, violations, selected-run combinations |
| `GET /api/puzzles` | list of bundled puzzles (id, difficulty) |
| `POST /api/load` | `{id}` load a bundled puzzle |
| `POST /api/new` | `{difficulty}` random bundled puzzle of that difficulty |
| `POST /api/digit` | `{row, col, digit}` enter/clear (0 = clear); in Try mode the digit is a guess. The reply carries `filledCells`: the move's cells in order (typed first, then any Lazy batch) so the page can stagger them |
| `POST /api/notes` | `{row, col, digit}` toggle note, or `{row, col, clearNotes}` |
| `POST /api/assist` | `{mode: "classic" \| "notes" \| "lazy"}` what happens after a typed digit; remembered between games |
| `POST /api/try` | `{on: bool}` Try mode on/off; off waits until pending guesses are resolved |
| `POST /api/keep` | keep the pending guesses as the player's own digits |
| `POST /api/discard` | drop the pending guesses; the board goes back exactly |
| `POST /api/undo` / `POST /api/redo` | history |
| `POST /api/restart` | restart current puzzle |
| `POST /api/hint` | `{level: 1..3}` |
| `POST /api/check` | `{level: 1..3}` position check; 2 adds the area, 3 the wrong cells |
| `POST /api/solve` | `{mode: "fill" \| "step"}` |
| `POST /api/notes/auto` | `{overwrite: bool}` |
| `POST /api/generate` | `{size?, difficulty, seed?, timeLimitMs?}` → `{jobId, job}`; 409 while one job runs |
| `POST /api/import` | `{text, load?}` parse pasted puzzle text; without `load` it is a check: `{ok, solutions: none/one/multiple/unknown, rows, cols}`; with `load` the puzzle becomes the current game (never when it has no solution) |
| `POST /api/generate/cancel` | `{jobId?}` → `{ok}`; 404 when no job runs |
| `GET /api/generate/status` | `{job}`: phase (running/done/failed/cancelled), progress (seedsTried, attempts), error |

## Extras (ranked by value to the player; built in phase 8 if they hold up)

1. **Pause the timer when the tab is hidden** — nobody should be timed while
   away; small JS + a `POST /api/pause` the server honors.
2. **Autosave to disk** — restarting the program keeps the game in progress
   (core save/load already exists; wire it to a file next to the puzzles dir).
3. **"Why is this red?"** — clicking a red run explains the violation in plain
   language ("two 4s in the 12-across run"); reuses the rules engine.
4. **Mistakes and hints counter** — shown in the win message; gives the session
   a score without spoiling anything.
5. **Printable puzzle** — a print stylesheet that outputs the current puzzle
   clean (no digits) for offline play.

Status (phase 8): all five built, finished and tested — they are also the
five weakest points fixed after the critical review (PROGRESS.md). None
dropped: each survived review as worth its cost.

## Decisions recorded here

- Undo history is not part of a save file: saves stay small and robust; a
  loaded game starts with an empty history. In-memory state (page refresh)
  keeps the full history.
- `revealed` is sticky for the session after using Solve (the answer was seen);
  Restart clears it. Solving never counts as a win.
- Timer is driven by the server (sum of deltas), so it survives page refreshes.