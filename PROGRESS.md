# PROGRESS

## Current phase
Phase 5 done. Moving to Phase 6 (website: server, JSON, game requests, page).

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
  ctest 6/6 green, zero warnings.

## Next step
- Phase 6 step 1: `src/server/json.{h,cpp}` (small reader/writer) and
  `src/server/sockets.{h,cpp}` + `src/server/http.{h,cpp}` + `src/server/server.{h,cpp}`
  (HTTP/1.1 on 127.0.0.1, Host/Origin checks, fixed file list, size/time limits,
  port fallback), with tests/test_server.cpp sending real requests incl. broken ones.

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

## Known problems
- Analyzer thresholds untested against real generated puzzles (phase 7).
- Logic engine tests cover technique 1 heavily; techniques 2/3 get integration
  coverage via the generator fuzz in phase 7 (soundness vs unique solutions).