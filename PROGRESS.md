# PROGRESS

## Current phase
Phase 6 done (server, game API, page). Moving to Phase 7 (generator).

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
  broken requests, empty puzzle library).
- Phase 6 step 3: the page — `web/index.html`, `web/style.css`, `web/grid.js`
  (grid build/update, run highlight, flags, notes, wrong-digit flash),
  `web/ui.js` (runs panel with struck-through combos, log, timer, dialogs,
  theme, menu), `web/app.js` (state, keyboard, numpad, all actions),
  `web/favicon.svg`. Server embeds `{state, puzzles}` into the page at
  serve time so the first paint shows the grid (also kills the empty-grid
  flash). Light/dark themes, phone layout with numpad, keyboard-only play.
  Verified for real: every request with curl against the running server,
  and headless Firefox screenshots (desktop light, phone, dark via
  ?theme=dark) inspected as images; timer 0:23 after a page reload proves
  the server-driven clock survives refreshes. ctest 10/10, zero warnings.

## Next step
- Phase 7: `src/core/generator.{h,cpp}` — symmetric pattern generator,
  random fill, clue computation, uniqueness via solver, retry on duplicates,
  seed + time limit, non-blocking and cancellable; then `puzzles/` with at
  least 5 easy + 5 medium + 5 hard bundled puzzles and a test that every
  bundled puzzle has exactly one solution.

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

- Page: the server injects `{state, puzzles}` JSON into
  `<script id="initial-state" type="application/json">` when serving
  index.html (`</` escaped as `<\/`); app.js applies it synchronously, then
  polls `/api/state` every second (polling also drives the timer).
- Page theme: saved in localStorage, else system preference; `?theme=dark|light`
  overrides for one load (used to screenshot the dark theme).
- Numpad shows under 900px width or on coarse pointers; grid cell size is
  computed in JS to fit the viewport.

## Known problems
- Analyzer thresholds untested against real generated puzzles (phase 7).
- Logic engine tests cover technique 1 heavily; techniques 2/3 get integration
  coverage via the generator fuzz in phase 7 (soundness vs unique solutions).
- Headless Firefox `--dump-dom` hangs on this page (setInterval polling);
  screenshots work, so DOM checks go through the API tests instead.