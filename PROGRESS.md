# PROGRESS

## Current phase
Phase 6 in progress: steps 1-2 done (transport, game API).

## Done
- Phase 0-4 (see git log): repo, board/parser, combinations/rules, solver,
  game state + DESIGN.md. All tested.
- Phase 5: `src/core/logic.{h,cpp}` — logic engine with techniques 1-3
  (single candidate / unique run combination, hidden single, naked pair/triple
  over all cell groups), persistent candidate state, plain-language reasons,
  `broken()` detection, `baseCandidates()`. `src/core/helpers.{h,cpp}` —
  hints (3 levels, mistake-aware, solver fallback when engine stuck),
  position check (solvable/dead-end/uncertain, blame search for wrong cells),
  fill solution (one undoable move, wrong digits marked, revealed flag),
  step-by-step solve (logic moves with explanations, honest fallback),
  auto notes (keeps player notes unless overwrite). `src/core/analyzer.{h,cpp}`
  — difficulty by techniques needed. Tests: test_logic (41), test_helpers (98).
- Phase 6 step 1: `src/server/json.{h,cpp}` (defensive reader/writer, 64-depth
  limit, surrogate pairs, strict numbers), `src/server/sockets.{h,cpp}`
  (loopback-only bind, port-range fallback, timeouts), `src/server/http.{h,cpp}`
  (request parse, response build, fixed content types), `src/server/server.cpp`
  (thread-per-connection, Host/Origin checks, fixed file list, header/body
  size limits, recv timeouts, stop pipe) and `src/main.cpp` (finds web/puzzles
  dirs, opens browser, Ctrl+C stop). Tests: test_json (42), test_http (51),
  test_server (42, real sockets incl. broken/hostile requests, port fallback,
  concurrency).
- Phase 6 step 2: `src/server/game_api.{h,cpp}` — all game endpoints from
  DESIGN.md except generation (state, puzzles, load, new, digit, notes,
  notes/auto, undo, redo, restart, hint, check, solve fill/step). One
  GameState behind one mutex; timer advances by request deltas and pauses
  while won; state carries cells, runs with live `fits` combinations,
  flagged cells, flags and history info. `/api/generate*` answers 501 until
  phase 7. Tests: test_game_api (192 checks, full game driven through real
  HTTP incl. a win, wrong-digit solve, auto-notes ask-before-overwrite,
  broken requests, empty puzzle library). ctest 10/10 green, zero warnings.

## Next step
- Phase 6 step 3: the web page — `web/index.html`, `web/style.css`,
  `web/app.js`, `web/grid.js`, `web/ui.js`, `web/favicon.svg`: grid first,
  then input, then all buttons and menus (the DESIGN.md minimum list).

## Decisions
- Working directory: `/home/yurii/Documents/Kakuro_game/kakuro`. Everything stays inside it.
- OS tested on: Linux (GCC 16.2.1, CMake 4.5.2). Will confirm in README.
- git user.name is `teaquilish` (for MIT LICENSE per section 6).
- Parser: tokens `#`, `.`, `D\A` (D/A >= 1 if present, no leading zeros); max 32x32;
  `;` comments; white cells never in row 0 / column 0.
- `boardToText` writes puzzle format only; game state serializes digits/notes/timer.
- Test framework: header-only CHECK/CHECK_EQ/RUN_TEST, exit code 1 on failure.
- Solver default node limit 1,000,000; deterministic MRV tie-break.
- Game state: batched CellChange moves; save files exclude undo history;
  `revealed` sticky until restart; server-driven timer.
- Logic engine technique numbering: 1 = single candidate / unique combination,
  2 = hidden single, 3 = naked pair/triple. Analyzer rating: Hard if engine
  stuck or > 60 steps; Medium if technique 3 used or > 25 steps; else Easy.
  (Thresholds to be tuned against generated puzzles in phase 7.)
- Step-solve sets `revealed` only when the grid becomes complete via the engine
  (partial engine help does not block a player win). Recorded here and in DESIGN.
- Renamed helpers' solve result struct to FillSolutionResult (collided with
  solver's SolveResult enum).
- Server: one thread per connection, request limit 8 KiB headers / 64 KiB body,
  5 s recv timeout, `Connection: close` (no keep-alive). Host must be
  127.0.0.1/localhost with the server's own port; POST additionally requires
  same-origin Origin. Static serving uses a fixed target→filename list only.
- HTTP parser accepts any method token; the router answers 405 for non-GET on
  static paths. parseHttpRequest resets the request struct (safe to reuse).
- Game API conventions: 200 answers carry `ok` plus `state` (null when no
  game); 400 = bad request, 404 = unknown endpoint/id or no game, 405 = wrong
  method, 501 = generation (phase 7). Unknown paths answer 404 before the
  method check. State cells are a flat row-major array; run `fits` are the
  combinations still consistent with entered digits (page never computes
  rules). Bundle layout: `puzzles/<difficulty>/*.kakuro`, id =
  `<difficulty>/<filename>`.

## Known problems
- Analyzer thresholds untested against real generated puzzles (phase 7).
- Logic engine tests cover technique 1 heavily; techniques 2/3 get integration
  coverage via the generator fuzz in phase 7 (soundness vs unique solutions).