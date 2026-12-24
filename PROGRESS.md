# PROGRESS

## Current phase
All phases done (0-9). Definition of done checked at the bottom.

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

- Phase 7 step 1: `src/core/generator.{h,cpp}` — symmetric pattern (density
  0.38, runs split when longer than 5, connected, 2..9 cells), random fill
  by backtracking, clues from the fill, uniqueness by solver. The walk:
  on Multiple, "chase" a different solution as the new fill (seen-board set
  prevents cycles); fallback single-cell mutation that also avoids seen
  boards; on Unique-but-wrong-difficulty, mutate and retry. Seed makes it
  reproducible; time limit and cancel flag always stop it. Solver now also
  records the second solution (`SolveOutcome::second`) — the generator needs
  it. Analyzer Medium band retuned after measuring real puzzles: technique 3
  or > 15 steps (was > 25; measured: 30% of engine-solvable unique puzzles
  sit in 16..25 steps, technique 3 never fired — Medium was unreachable).
  Tests: test_generator (fuzz over sizes 4..9 verifies unique solution,
  clue/solution agreement, text round trip; determinism, cancel, time limit).
  ctest 11/11, zero warnings.
- Phase 7 step 2: `/api/generate`, `/api/generate/status`,
  `/api/generate/cancel` — one job at a time on its own thread (409 while
  running), multi-seed retry inside the overall deadline, progress =
  seeds tried + attempts; the finished puzzle becomes the current game
  right away. game_api.cpp split to respect the ~400-line rule:
  `game_api_generate.cpp` (job), `game_api_state.cpp` (state JSON),
  `api_support.h` (shared helpers). Page: New group = size (4..16) +
  difficulty selects + Generate/Random buttons; progress bar with live
  seeds/attempts text and Cancel; the running job is embedded in the
  initial-state JSON so a reload shows the bar on the first paint.
  Fixed two page bugs found by screenshot review: the author `display`
  rules beat the `hidden` attribute (global `[hidden]` guard added), and
  the empty grid frame showed as a stray strip when no game is loaded.
  Verified with curl (full job → done → game switched; cancel while idle
  404s) and headless Firefox screenshots (desktop light/dark, phone) —
  bar with progress text visible. Tests: test_game_api now also asserts
  the embedded running job. ctest 11/11, zero warnings.
- Phase 7 step 3: `tools/bundle_puzzles.cpp` — fixed plan of 15
  (difficulty, name, size, seed) combinations, seed loop + 60 s per-entry
  deadline, never overwrites, re-verifies every puzzle (parse back +
  solver says Unique) before writing. `puzzles/` now holds 5 easy + 5
  medium + 5 hard, all produced by the generator (nothing copied).
  `tests/test_bundled.cpp`: every bundled puzzle parses, has exactly one
  solution, ≥5 per difficulty (34 checks). Verified the page against the
  real bundle with curl + a headless Firefox screenshot (9x9 medium,
  light theme). ctest 12/12, zero warnings.

- Phase 8 review (done): scripted playthrough against the real server —
  load, duplicate-digit mistake (flag + red digits + struck-out combos),
  hint 1-3 (plain-language reasons; mistake-aware), check 1-3 (dead-end
  explained), auto notes, undo/redo, full-solution win (banner), generate
  easy 7x7 → new game, digits in the generated puzzle. Screenshots taken
  (mistake, win, generated). The five weakest points, in player pain
  order:
  1. Red/pink feedback does not explain itself until you run Check —
     clicking a bad run should say why ("two 4s in the 12-across run").
  2. The timer keeps counting while the tab is hidden (deltas between
     requests include the away time).
  3. Progress is lost when the program restarts (no autosave).
  4. The win message says nothing about how the game went (hints used,
     mistakes made).
  5. No way to print the puzzle for offline play.
  These map 1:1 onto the DESIGN.md extras 3, 1, 2, 4, 5 — fixing them
  builds the extras, each finished and tested.

- Phase 8 fix 1 (weakest point 1, = DESIGN extra 3): bad runs explain
  themselves — `runExplanation()` in rules (plain language for duplicate /
  sum-too-large / wrong-sum), carried in the state as `reason`, shown in
  red under the run header in the panel. Tests: test_rules
  (testRunExplanation, exact strings), test_game_api (duplicate run
  carries the reason). Verified with a headless screenshot. ctest 12/12.

- Phase 8 fix 2 (weakest point 2, = extra 1): `POST /api/pause`
  `{paused}`; the page sends it on visibilitychange (and on load when the
  tab starts hidden); while paused tickLocked skips accumulation, and any
  single delta is capped at 5 s so machine sleep never bills play time.
  State carries `paused`. Test: testPauseStopsTimer (bad bodies 400,
  timer frozen while paused, runs again after unpause). ctest 12/12.

- Phase 8 fix 3 (weakest point 3, = extra 2): autosave — every successful
  POST writes the game to `save.kakuro` next to the puzzles directory
  (gitignored); startup restores it (broken save ignored); the generator
  worker persists the new game too. Undo history is not saved (DESIGN).
  Test: testAutosaveRestores (two servers sharing a dir: digits/notes
  come back, no undo history). Verified live: killed the server, started
  it again, digits and timer restored. ctest 12/12.

- Phase 8 fix 4 (weakest point 4, = extra 4): session score — GameState
  counts mistakes (a digit entry that turns a run red) and hints used
  (any hint answer, including the mistake warning); the win banner and
  log show "· N hints · M mistakes"; restart clears the counters; the
  counters ride along in saves ("SCORE" line, old saves default to 0).
  Tests: test_gamestate (counters, round trip, restart), test_game_api
  (duplicate + hint counted, restart clears). ctest 12/12.

- Phase 8 fix 5 (weakest point 5, = extra 5): printable puzzle — Print
  button in the helper row; `@media print` hides all chrome and every
  digit/note so the sheet shows a clean puzzle. Verified structurally
  (button + rules served, page otherwise unchanged in screenshots); the
  print *preview* itself could not be rendered: headless Firefox has no
  print mode and no Chromium is installed — look unchecked, as the spec
  allows when no browser can do it.
- Phase 8 review extras: all five DESIGN.md extras are built and tested
  (they are exactly the five fixes above); none dropped. ctest 12/12,
  zero warnings.

- Phase 9: `start.sh` — the one entry point the user asked for: it
  configures+builds incrementally and then execs the server (works from
  any cwd). README quick-start points at it; the manual cmake steps stay
  as the documented alternative.
- Phase 9: README.md (what the game is, screenshot, rules, controls,
  build steps for the tested system, puzzle file format, bundling tool),
  MIT LICENSE (name from git config: teaquilish), screenshot.png.
  Compliance audit: the only find_package is Threads; all includes are
  std or project-local; the page links nothing outside 127.0.0.1 (the SVG
  xmlns is a namespace identifier); every tracked file was written here.
  Clean clone (into build/clean-clone) built from scratch by following
  only the README — zero warnings — and ctest 12/12; its server serves
  the 15 bundled puzzles. Removed the personal path from this file.

## Review fixes and redesign (open items)
Second task round. Work on exactly one item at a time; for each item:
write a measurement/test that shows the problem and save the result, fix
it, run all tests, then look at it as a player would (play or new
screenshots) and write down the 3 worst things left; repeat until an
item is genuinely good. Items 3-6 expect 3-6 rounds.

- [x] 1. Crash: the server never cleans up finished threads — done, see
  "Item 1 result" below. Give each
  worker a shared `std::atomic<bool> done` set as its last action; the
  accept loop joins and erases done workers; catch `std::system_error`
  when starting a thread, close that connection and keep serving.
  Test: thousands of requests, stored worker count stays small.
- [x] 2. Check position blames correct digits — done, see "Item 2
  result" below. Compare entered digits
  with the unique solution (`wrongDigitsVs()`); for multi-solution
  puzzles keep a search but stop once the board is solvable. Level 2
  points at a small area (the runs with wrong digits), not every cell.
  Tests: one wrong digit before/between/after correct ones; two wrong.
- [x] 3. Puzzles are mostly empty black squares — done, see "Item 3
  result" below. Goals: >=50% white
  cells excluding row 0 and column 0; white cells in the first and last
  playable row and column; exactly one solution; runs mostly 2..5.
  Measure the white share per generation stage first; improve the
  method, do not quietly lower the goal.
- [x] 4. "Hard" means our own logic got stuck — done, see "Item 4
  result" below. Add stronger human
  techniques (candidate elimination by run arrangement, overlapping-area
  sum comparisons), each explained in plain language; rate difficulty by
  hardest technique needed and its frequency, not step count; every
  bundled and generated puzzle must be solvable by the logic engine
  start to finish. Replace all 15 bundled puzzles; extend test_bundled.
- [x] 5. Redesign the page: calm/crisp/a little playful; the given color
  table as CSS variables (contrast >= 4.5); board is the star (invisible
  clue-less black cells, faint diagonal, rounded cells with gaps, big
  digits, 3x3 notes, faded finished-run clues); desktop layout (quiet
  top bar, board center, right rail: combos, numpad, tools row, Hint as
  the single main button, More menu); phone layout (44 px buttons);
  single-cycle Hint button; fixed message area; hover/pressed/focus/
  disabled states; <200 ms animations + reduced-motion; own SVG icons
  with labels. Screenshots: light+dark at 1366x768, 1920x1080, 390x800
  with empty / half-solved+notes+mistake / new-puzzle window / win;
  inspect every one, fix, repeat.
- [x] 6. Lazy mode and Try mode. Assist setting Classic/Notes/Lazy
  remembered between games. Lazy: after a player digit, fills cells that
  are now forced (last empty cell of a run; cell with one candidate left
  in its runs), no chain reactions, staggered helper-color fill, one undo
  reverts all of it, never uses the hidden solution, win message says
  Lazy was used. Try mode: guess digits look different, Keep/Discard
  (Discard restores board+notes exactly), check works inside it.
  Logic in src/core with tests for every rule, undo and mid-play refresh.
- [x] 7. Import your own puzzle: window with the text format, parser
  error message, solution-count report (none / one / multiple), a short
  format example.

Current item: all seven done; finish checklist done (see "Finish" below).

## Finish (after item 7)
- ctest 13/13 in the main build and in a clean copy of the committed
  tree (cmake -S . -B build; cmake --build; ctest), per the README.
- README screenshot replaced: the old picture was the pre-redesign beige
  page; screenshot.png now shows the current design mid-game (correct
  digits, two note cells, calm light theme). README text updated:
  settings/Try/import bullets, the New puzzle window wording, 13 suites.
- Final screenshot round inspected (half light/dark/phone with the
  mistake signs, win card, plus the item 6/7 windows after their fixes).
- Report data (tools throwaway, core analyzer): every bundled puzzle
  solves with logic alone (needsSearch = no). White share of inner
  cells / hardest technique: easy welcome 88.9%/1, garden 68.8%/1,
  meadow 75%/1, stroll 56%/1, sunrise 56%/1; medium ridge 68%/3,
  climb 64%/3, canyon 61.1%/4, summit 55.6%/4, plateau 50%/4; hard
  vortex 63.9%/4, labyrinth 63.9%/4, abyss 56.2%/4, tempest 56.2%/4,
  maze 52.8%/4.

## Item 1 result: server thread reaping
- Measurement before the fix: 2000 sequential requests grew VmSize from
  7.8 MB to 16.6 GB (maps 43 -> 55) while `Threads: 1` — the threads had
  finished but were never joined, so their 8 MB stacks stayed mapped.
  The review report measured 82 GB and an uncaught `std::system_error`
  before 70k requests; the old reaper tested `!joinable()`, which a
  finished-but-unjoined thread never is, so nothing was ever erased.
- Fix in `Server::run()`: each worker is a `Worker{std::thread,
  shared_ptr<atomic<bool>> done}`; the worker sets `done` as its very
  last action; the accept loop joins and erases done workers (and empty
  slots left by a failed spawn) on every new connection. Spawn failures:
  `std::bad_alloc` on the slot push closes that connection and keeps
  serving; `std::system_error` from `std::thread` construction leaves the
  slot empty for the reaper and closes the connection. `workerCount()`
  mirrors the stored count for tests.
- Test: `test_server.cpp::testWorkerReaping` — 1500 sequential requests
  all answered, then stored workers <= 8. Before the fix the stored
  count grew by one per request (the VmSize numbers above are that leak
  made visible). ctest 12/12 after the fix.
- Measurement after the fix: 10k requests -> VmSize 229 MB (maps 49);
  20k requests -> the same 229 MB: it plateaus (glibc arena high-water
  under 4-way concurrency), it no longer grows per request.
- Player-eye pass: nothing visible changed (page, timing, answers all
  identical; the whole API suite passes). The 3 worst things left:
  1. Finished workers are joined when the *next* connection arrives, so
     an idle server holds the last few stacks until then. Bounded by
     concurrency, not by request count — acceptable, reaping on a timer
     would add complexity for nothing a player feels.
  2. `workerCount()` is a test window into internals; there is no
     runtime metrics endpoint. Kept that way: the API surface stays what
     the spec defines.
  3. The plateau (~230 MB virtual) comes from glibc thread arenas, not
     from our data; trimming is platform-specific and would not change
     anything a player sees. Left alone on purpose.

## Item 2 result: check position no longer blames correct digits
- Measurement before the fix: with one wrong digit and five correct ones
  the level-3 blame search named the wrong digit plus three correct ones.
  Cause: the search blanked a digit, kept it blanked and re-solved; once
  the probe was solvable it stayed solvable, so every later entered digit
  was blamed too.
- Fix in `helpers.cpp::checkPosition`: for a puzzle with exactly one
  solution (every bundled and generated puzzle), the dead-end branch now
  compares entered digits with the solution via `wrongDigitsVs()`. For a
  puzzle with several solutions the blank-one-and-resolve search stays
  but stops at the first digit whose removal makes the board solvable.
  Level 2 now highlights the runs that hold the wrong digits (a small
  area, no cell names); level 3 names the wrong cells; level 1 unchanged.
- Tests: `testCheckBlamesOnlyWrongDigit` (wrong digit at the first /
  middle / last white cell of a bundled easy puzzle, among correct ones:
  level 3 names exactly it, level 2 area equals exactly its runs, level 1
  names nothing) and `testCheckBlamesTwoWrongDigits` (both named, area =
  both runs). test_helpers now 128 checks, 0 failures; ctest 12/12.
- Player-eye pass through the real HTTP layer (welcome.kakuro, one wrong
  digit at (2,2) among six correct): level 1 plain dead end; level 2
  "…The highlighted runs hold the problem." with a 5-cell area instead
  of all 7 entered cells; level 3 "These digits are wrong: (2,2)." only.
  The 3 worst things left:
  1. The level-2 area is the union of both runs of a wrong cell, so on a
     9-cell run it can be ~17 cells. Still an area, not the whole board;
     narrowing it further would need per-run contradiction analysis that
     the unique-solution comparison already makes unnecessary.
  2. On a multi-solution puzzle the fallback still highlights every
     entered cell when no single digit is clearly wrong (rare; bundled
     and generated puzzles are unique, so players almost never see it).
  3. The level-3 list names cells in scan order; for many wrong digits
     the message gets long. Acceptable: it is the "which cells" answer.

## Item 3 result: the generator grows dense, unique puzzles
- Measurement before the fix: the 15 bundled puzzles (the old
  generator's output) had a white share of 6..56% (welcome 56%, garden
  30%, sunrise 24%, plateau 21%, vortex 6%) and **never** a white cell in
  the last playable row or column — the pattern loop only touched
  r,c = 1..n-2. The old method shrank because density 0.38 gave ~31%
  white before repair, and `repairPattern` blackened every length-1 run,
  which created new length-1 runs (cascade). An intermediate attempt
  (dense pattern + biased fill + repair walk) measured 0/3 success for
  easy/medium and 60/60 "multiple solutions" — dense patterns simply do
  not become unique by repair.
- New method (`generator_pattern.cpp`, growth walk): start from the
  smallest unique Kakuro (a 2x2 block) and repeatedly add a single cell,
  a domino or a 2x2 block next to the existing white cells, keeping every
  run at 2..5 cells and re-solving after every addition — uniqueness is
  therefore true by construction, no repair walk. Digits prefer sums with
  at most two combinations (the old biased-fill idea, applied per
  addition) for easy/medium so dense puzzles stay hand-solvable; hard
  leaves them unbiased. A directed border pass puts white cells in the
  first and last playable row and column (a white cell on the last row
  mirrors to row 0 under 180-degree symmetry, so full symmetry and the
  border goal are incompatible; the walk is not symmetric anymore, see
  the generator.h comment). Share targets: easy 50%, medium 56%, hard
  66%, jittered per retry.
- Stage measurements (`GrowResult.shareAfterGrow` vs `share`): the main
  growth stops at the target (n=9: 50% grown, 56% after borders; n=7:
  52..55% grown, 52..66% final); when growth dead-ends early the border
  pass still extends the blob (n=10 seed 2: 33% grown, 53% final). No
  stage shrinks the share anymore.
- After the fix, measured over sizes 4..12 and seeds 1..5: white share
  52..88% (easy 56..88%, medium 63..72%, hard 52..80%), all four border
  lines white in every result, every run 2..5 cells, every puzzle unique
  (solver-verified in the tests), generation mostly <= 300 ms (worst
  measured: 2.6 s for a 12x12 hard seed).
- Difficulty reachability under the >=50% goal (measured, seeds 1..5):
  easy fits sizes 4..6 only (one logic step per white cell, easy allows
  <= 15 steps, and 7x7 already forces >= 18) — `generatePuzzle` now
  rejects easy above size 6 with a clear error instead of burning the
  time limit. Medium fits 6..8 (n=5 can never exceed 15 steps; at n>=9
  the logic engine always sticks, the technique gap item 4 fixes). Hard
  is reachable at every size 4..12.
- Tests: test_generator combinations re-measured with the new generator
  (its header comment documents the policy): easy fuzz at sizes 4..6
  seeds 1..3, medium fuzz at size 7 seeds 1/3/4, hard fuzz at size 9
  seeds 1..3, same-seed and different-seed checks at size 6 easy seeds
  2/3 (verified identical / differing), difficulty combos easy 5x1,
  medium 6x1, hard 9x1. 142 checks, 0 failures; ctest 12/12.
- Player-eye pass: ASCII before/after renders plus two in-browser
  screenshots (generated hard 9x9 and easy 5x5 loaded through the real
  API). The old vortex was a 4x4 island in a sea of black; the new
  boards fill the grid with interlocking runs and read as real Kakuro.
  The 3 worst things left:
  1. The growth walk makes organic, sometimes diagonal staircase shapes
     (the easy demo is a staircase); classic puzzles look more orthogonal
     and designed. It plays and reads fine, so not a player-annoyance
     yet, but placement scoring that prefers axis-aligned extensions is
     the obvious next improvement.
  2. Medium is unreachable at sizes >= 9 and easy at sizes >= 7 under
     the >=50% goal; the UI still offers any size per difficulty, so a
     "new medium 9x9" spins until the time limit. Item 4's technique and
     rating rework is what unlocks the larger sizes; until then the size
     menu should respect the reachable ranges.
  3. Growth occasionally dead-ends below 50% (measured: 9x9 seed 3 stops
     at 43%, 10x10 seed 1 at 48%); seed retries rescue most requests,
     but some (size, seed) pairs fail within the limit, and 12x12 hard
     can take seconds per seed.

## Item 4 measurement (step 1): the engine gives up on every "hard"
- All 15 bundled puzzles analyzed with the current logic engine: the 5
  hard ones (abyss, labyrinth, maze, tempest, vortex) stick at step 3,
  8, 1, 12 and 0 respectively — none is solvable by the engine start to
  finish. The 10 easy/medium ones all solve with techniques 1-2.
- Generated puzzles (item 3's generator): every hard one sticks by
  construction (unbiased digits, search is the only way out); medium and
  easy solve. So today "hard" means "our own logic got stuck", exactly
  as the review says, and the rating's step-count rule does the rest
  (canyon: 30 steps, technique 1 -> medium; tempest: 12 steps, stuck ->
  hard).
- What is missing, per the review: candidate elimination by run
  arrangement and overlapping-area sum comparisons, each with a plain
  language explanation; difficulty by hardest technique needed and its
  frequency instead of step count; every bundled and generated puzzle
  solvable by the engine start to finish; all 15 bundled puzzles
  replaced; test_bundled extended.

## Item 4 result: techniques the engine actually has, honest ratings
- Fix, techniques (`src/core/logic_techniques.cpp`, new file so logic.cpp
  stays put): technique 4 = run arrangement — list every way the run can
  add up, cross out the arrangements that cannot be placed on the cells'
  candidates (small bipartite matching), force the run when one survives,
  else rule out every digit no surviving arrangement can place; technique
  5 = overlapping sum comparison — equal-length, equal-sum runs crossing
  in one cell: the sides must add up to the same total, so arrangements
  that cannot pair rule digits out for the crossing cell and the sides.
  Both explain themselves in plain language ("...has 5 ways of adding up,
  2 of them fit the digits its cells can still hold..."). Wired into
  `nextStep()` after the naked-subset pass; the analyzer counts every
  technique use across chains and forced steps.
- Rating rework (`analyzer.cpp`): hardest technique seen decides the
  level, frequency breaks ties — techniques 1-2 easy, 3 medium, 4 hard
  when frequent (>=3) or 5 at all; a stuck engine is still hard, but
  `generatePuzzle` now only accepts `!needsSearch && rating == target`,
  so no shipped or generated puzzle can stick.
- Bundle replaced (all 15, same names): `bundle_puzzles` plan updated to
  the measured-feasible combos (easy 4..6, medium 6..7, hard 7..9) and
  gained `--force`. Measured after: every puzzle engine-solvable start to
  finish (0 stuck), rated as its folder, 50..88% white, all four borders
  white, runs 2..5, analysis <= 1 ms. test_bundled extended to check all
  of that (275 checks).
- Reachability measured and made honest: `maxFeasibleSize()` in core
  (easy 6, medium 7, hard 9 — above that the dense layout forces harder
  techniques; medium 8 flaky, hard >=10 unreachable in budget).
  generatePuzzle rejects bigger combos instantly (test asserts < 100 ms);
  the server answers 400 instead of starting a job that burns seeds
  (measured before: 999k seeds/s on easy 7x7), defaults to the max
  feasible size, and embeds `feasibleMax` so the page rebuilds the size
  menu per difficulty.
- Player-eye round (real server + screenshots): found and fixed three
  honesty bugs — (1) a hint on a solved board said "no simple technique
  remains... needs trial and deeper reasoning" (now "already solved");
  (2) a level-2 hint claimed "no simple technique remains" while the
  engine had actually ruled digits out along a chain that forces nothing
  yet (levels 1+2 now share the chain findings); (3) the puzzle dropdown
  showed a different name than the board after a reload (now synced;
  non-bundled games show "current puzzle"). Verified live: win tempest
  with hints -> "already solved"; easy+7x7 -> instant 400; easy default
  -> 6x6 done in one seed; screenshot shows the clamped 6x6 menu.
- Tests: test_logic (+testRunArrangementUnblocksOldSearchGrid; the stuck
  fixture moved to an all-7 grid where no technique fires — the old 13/10
  grid is no longer technique-silent), test_helpers (+shares-chain,
  +solved-board, stuck-hint on the silent grid), test_generator
  (+feasible-max gate), test_game_api (cancel job moved to hard 9x9,
  still seconds long). ctest 12/12, zero warnings.
- The 3 worst things left (player eye):
  1. The welcome puzzle is now a tiny 4x4 (88% white) floating in a
     mostly-empty page — the first impression is "unfinished". Layout is
     item 5's job; noted so the redesign starts from it.
  2. Generated layouts still grow organic staircases with lumpy all-black
     regions (item 3's worst-1): the >=50% share is an average, so a
     corner can be empty. Plays fine; placement scoring is the fix.
  3. Technique 5 never fires in any shipped puzzle — every hard solve is
     carried by technique-4 frequency. It is implemented, tested and
     explained, but no content needs it yet; harder content or a t5-only
     bundle entry would show it off.

## Item 5 round 1: the review text and the before-picture
- The review's full text (colors table, board/layout/behavior rules,
  screenshot matrix) is kept verbatim in `REVIEW.md` so no round works
  from memory. Headless-Firefox note: it reports `prefers-color-scheme:
  dark` by default, so theme screenshots must pass `?theme=light|dark`
  explicitly (the first "light" captures were dark; identical bytes gave
  it away).
- Baseline screenshots taken and inspected (b5_*.png in the session tmp:
  empty/half-solved+notes+mistake/win at 1366x768 light+dark, 390x800).
  What fails the review, in the owner's words mapped to evidence:
  1. "Beige everywhere" — the light theme's page and panels are beige.
  2. "Heavy black grid" — clue-less black cells render as near-black
     boxes; the light theme is full of strong dark areas.
  3. "A loose pile of buttons that all look equally important" — Check
     position, Solve, Step, Auto notes, Undo, Redo, Restart, Print are
     identical pills; Hint is a dropdown plus a button, not one cycling
     button; no single main action.
  4. Top bar is a row of dropdowns (Puzzle/Play/New/size/difficulty/
     Generate/Random); the review wants one "New puzzle" window.
  5. Desktop has no number pad at all (hidden >= 900 px); the rail order
     and the More-menu grouping do not exist.
  6. Messages live in a flow log inside the panel and the win toast
     covers the top of the board; nothing fixed near the board.
  7. The board does not use its space: a 4x4 floats small in a huge
     empty page; no use of the vertical room on a laptop.
  8. Mistakes are red-only (no second sign); clue numbers crowd the
     thick diagonal; digits are small (~35% of the cell), notes tiny.
  9. No animations, no reduced-motion handling, no SVG icons besides the
     theme toggle; no hover/pressed/focus/disabled system.
  10. Phone: combinations sit below the pad and off-screen; no "open
     above the pad when needed"; the control rows are not 44 px.
- These ten are the round-2 worklist; the redesign rebuilds layout and
  style from the REVIEW.md rules instead of polishing this page.

## Item 5 round 2: the redesign (rebuilt page, three screenshot rounds)
- The page was rebuilt from REVIEW.md, not polished: new `index.html`
  (quiet top bar, board centre, right rail combos/pad/tools/Hint+Check/
  More, one New puzzle `<dialog>`, win card), new `style.css` (the
  review's colour table as CSS variables for both themes, contrast
  checked by hand: worst text pair ~5.1:1), `grid.js` (invisible
  clue-less cells, thin faint diagonal top-left→bottom-right, rounded
  gapped cells, 55% digits, 3x3 notes, done-run green, pop/pulse
  animations), `ui.js` (fixed message area, panel, dialogs, win card),
  `app.js` (single cycling Hint, More menu, New puzzle window wiring,
  phone orders). Core gained helper-filled-digit tracking (commit
  bcee04b) so the page can tint hint/solve/step fills.
- Screenshot matrix (2 themes x 3 viewports x 4 states) taken with
  `?theme=…&reduce=1`; headless animations do not run, hence `reduce`
  (same effect as prefers-reduced-motion). Three rounds of
  measure→fix→re-shoot. What the rounds caught, in order:
  1. `display: flex/grid` rules beat the `hidden` attribute — the More
     menu was always open. Fixed with a global `[hidden] { display:
     none !important; }`.
  2. The diagonal ran bottom-left→top-right, so the across number sat
     on its line. Flipped to top-left→bottom-right; numbers now sit
     clear in their triangles (verified with a DOM geometry probe).
  3. `.cell.white.hl` (3 classes) beat `.cell.flag` (2): a mistake
     inside the highlighted run lost its red. Raised flag to
     `.cell.white.flag` and added a firm ring for selected+mistake.
  4. Phone rail: `flex-direction: column` + `flex-wrap` wraps into
     columns, not rows — More fell below the fold. The phone rail is
     now an explicit grid: Combinations+More share a row, then
     Hint/Check, tools, and the pad last (thumb reach), all ≥44 px;
     everything fits 390x800 without scrolling.
  5. The "win" state kept showing no overlay: `/api/solve` sets
     `revealed`, and `setRevealed` wipes `winTimeMs_`, so a solve can
     never win. The screenshot setup now steps until one cell is left
     and fills it with hint level 3 (a normal move) — a real win.
  6. Two environment traps, not code bugs: the running server binary
     predated the helper-flag build (stale `helper: 0` everywhere) —
     restart the server after every core change; and headless Firefox
     cached the page (identical screenshot bytes) — pass a cache-
     buster or restart the server when a change does not show up.
  7. `fit()` ignored the grid gap (latent overflow at large caps) and
     the inline `--cell` beat the print rule — gap now counted, print
     uses `!important`.
- Round-2 player eye, three worst things left: (a) the combos panel
  scrolls and can cut a reason mid-sentence on long runs (42vh now;
  acceptable, it is a scroll area); (b) the reserved message band is
  dead space when empty — the deliberate price of "messages never move
  the layout"; (c) at <380 px wide the top bar truncates the puzzle
  name (ellipsis, still readable). None would annoy enough to start
  another round; they go into the final report as shortcomings.
- ctest 12/12 after the round; no compiler warnings. Note: the More menu
  lists Solve/Step/Auto notes/Restart/Print now; the review also wants
  Import there — it joins with the import window in item 7.

## Item 6 result: Lazy mode and Try mode
- Core rules in `src/core/assist.{h,cpp}`: `forcedFillsAfter` (a cell is
  forced when exactly one digit can complete all of its runs — the
  intersection of its across/down candidate sets, same reading as the
  logic engine) and `notesAssistAfter` (the same masks as pencil notes).
  A broken run (duplicate digit or sum over the clue) forces and notes
  nothing; one level only, the fills never look at each other (no chain
  reactions); the hidden solution is never consulted.
- `GameState`: in Lazy/Notes mode a typed digit joins its forced fills
  into ONE move (one undo reverts the lot), fills carry the helper tint;
  helper fills, clears and Try-mode guesses never trigger the assist.
  Try mode: guesses are not undo moves; per-cell snapshots (digit+notes)
  taken at the first guess; `keepGuesses` keeps them as the player's own
  digits (helper flag cleared), `discardGuesses`/`clearGuessAt` restore
  the snapshots exactly; undo leaves guesses untouched; restart clears
  guesses but keeps the Try switch; `winUsedLazy` set when a Lazy batch
  completes the win. Save format gained `ASSIST <Name>`, `TRY <0|1>` and
  `T idx digit notes oldDigit oldNotes` lines; older saves load with
  defaults, a bad assist name is rejected like any bad line.
- Server: `POST /api/assist`, `/api/try`, `/api/keep`, `/api/discard`;
  settings live on the server (`assistMode_`, `trySetting_`) so they are
  remembered between games and survive a reload; state carries `assist`,
  `tryMode`, `winUsedLazy` and a per-cell `try` flag; the digit reply
  carries `filledCells` (move order: typed cell first, then the batch);
  hint/solve and turning Try off wait until pending guesses are resolved;
  Check and auto notes work inside Try mode.
- Page: the theme button became a settings button opening one window
  (theme radios, assist radios, Try checkbox — all synced on every
  render, so a rejected change snaps back). Try mode: dashed underline
  on guesses (a sign beyond colour), dashed outline + quiet line above
  the pad while on, Keep/Discard row while any guess exists. Lazy: the
  batch fills stagger behind the typed digit (~70 ms apart, helper
  tint), the message area says "Lazy filled N more cells — one Undo
  brings them all back", the win card adds "Lazy filled the last cells".
- Tests: `tests/test_assist.cpp` (7 tests), five new gamestate tests
  (Lazy/Notes/restart-keeps-settings/try/winUsedLazy/save-load), two new
  api tests (assist endpoint incl. filledCells + undo; try endpoint incl.
  blocked hint/solve and keep/discard). ctest 13/13.
- Player-eye rounds (screenshots in /tmp/opencode/shots_i6): round 1's
  three worst things were (a) the assist radio never showed the current
  choice — the server names modes "Lazy" while the radios hold "lazy",
  (b) with Try on and no guesses yet, nothing on the page said so beyond
  a cryptic dashed pad outline, (c) after a Lazy batch the player saw
  digits appear with no explanation and no hint that Undo covers them.
  Fixed: case-insensitive radio sync, a quiet try-note line above the
  pad, the Lazy status message. Round 2: dashed guesses and the note
  read well on desktop and phone; nothing left that would annoy.

## Item 7 result: import window
- `POST /api/import {text, load?}`: the parser's own error (line/column +
  what it expected) is the error message; a successful parse is checked
  with the solver (stops at two solutions) and reported as
  `solutions: none|one|multiple|unknown` ("unknown" = node cap reached,
  said plainly instead of guessed). Without `load` it only reports; with
  `load` the puzzle becomes the current game ("Your puzzle", autosaved,
  play settings carried over). A puzzle with no solution is never
  loaded — 400 with the reason. Note: the parser itself rejects
  impossible sums (e.g. 2 for two cells), so "none" needs feasible but
  contradictory clues (e.g. across 3/3 with down 3/17).
- Page: "Import puzzle…" in the More menu opens the window: format help,
  a pre-block example, textarea with a matching placeholder, one verdict
  line (red for errors and for "0 solutions"), Check text then Import.
  `?import=1|err|ok` pre-fills the three looks for screenshots.
- Tests: testImport (bad text 400 with the parser error; spec text one;
  none reported and load blocked; multiple reported and loaded; settings
  carry over). ctest 13/13.
- Player-eye rounds: round 1's worst things were the imported puzzle
  titled "imported" in the top bar (now "Your puzzle"), a placeholder
  missing the trailing backslash, and (phone) checking the dialog fits —
  it does. Round 2 clean on desktop and phone.

## Redesign after the finish (owner request)
- The owner played and said the design looked "too sloppy" and asked for
  a modern, clean, eye-catching rebuild, using two qwen subagents: one
  thought it up (REDESIGN.md, "Ink, paper, and one voltage" — neutral
  tiered surfaces, hairlines, layered shadows, keycap buttons, one
  indigo accent for action; full token tables + 43-pair contrast audit
  for a near-white and a near-black theme), one implemented it in web/
  only. The owner's earlier complaints stayed fixed: clue diagonal 2 px
  and plainly visible, selection ring readable on every background.
- Corrections the parent applied on top of the subagents' work:
  (1) the doc's dark --sel-ring #1E2130 is ~1.1:1 on the dark mistake
  tint — dark uses a light ring (#FFE08A) instead; (2) the phone top
  bar truncated the puzzle name and wrapped the New puzzle button —
  the label shortens to "New" and the difficulty tag hides under 560 px.
- Verified: node --check on all JS; ctest 13/13; screenshot matrix
  (halfclean light/dark/phone, mistake light/dark, win, settings,
  try, lazy, import) inspected; selected+mistake shows tint+ring in
  both themes; helper cells keep the corner dot sign. README
  screenshot.png replaced with the new design.
- The board tray (clue-less black cells show the tray colour, not a
  heavy black box) is the one recorded deviation from REVIEW.md, with
  rationale in REDESIGN.md §5.2.

## Next step
- Nothing open: all seven review items, the finish checklist and the
  redesign are done. New play-round notes go to PROBLEMS.md.

## Hotfix after the first real user report: blank page
- Symptom: the user's browser showed a blank (partly restored, stale) tab
  and nothing ever loaded. Diagnosis: the server process had ONE thread,
  parked in `do_wait` — `main()` opened the browser with
  `std::system("xdg-open …")` and waited for it, and on this desktop
  `xdg-open` waits for the browser to quit. The accept loop never ran;
  every request sat in the listen backlog. All earlier visual checks used
  `--no-browser`, which is why this never showed up before.
- Fix: the opener is now a detached child — `fork()` + `setsid()`, the
  child closes the inherited listen fd (so the port is not kept bound by
  the browser process), then `execl`s `sh -c xdg-open …`; the parent does
  not wait (`SIGCHLD` ignored, so no zombie). Serving can no longer be
  blocked by anything the desktop does with the browser.
- Verified: with a fake `xdg-open` that sleeps 20 s, the server answers
  `/` and `/api/*` immediately and the opener child is a session leader
  (detached); full page screenshot from the fixed build; ctest 12/12.
- Port note: with the old code the browser chain inherited the listen fd
  and kept 8081 bound without ever accepting (a "black-hole" port) until
  it exited; the stuck server was killed (SIGKILL: its main thread was
  parked in the old wait), the user's frozen browser window was left
  alone — closing it frees 8081 again. The fix closes that fd in the
  child, so this cannot recur.

## Definition of done (SPEC.md section 9)
- [x] Clean clone builds by following the README (build/clean-clone).
- [x] All tests pass (ctest 13/13 in the main build and the clone).
- [x] A puzzle can be played start to finish in the browser (scripted
      playthrough + screenshots: mistake, helpers, win banner).
- [x] Hints, position check, solve, step solve, auto notes from the page.
- [x] Critical review done; the five weakest points fixed (= the five
      extras, each built and tested).
- [x] Generator produces puzzles with exactly one solution (fuzz +
      bundled test).
- [x] 15 bundled puzzles (5/5/5), all checked by the solver.
- [x] README, license and screenshot in place.
- [x] Builds offline; contains nothing made by others.
- [x] Everything committed locally; nothing pushed; no remote.

## Decisions
- Working directory: the `kakuro/` folder of this repository. Everything
  stays inside it (no personal paths in committed files).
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
  2 = hidden single, 3 = naked pair/triple, 4 = run arrangement,
  5 = overlapping sum comparison (4-5 live in logic_techniques.cpp).
  Analyzer rating (item 4): hardest technique used decides the level —
  1-2 easy, 3 medium, 4 hard when used >= 3 times or 5 at all; a stuck
  engine is hard, but generation only accepts engine-solvable puzzles.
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
- Page (item 5 rebuild): the rail always carries the numpad; on phones
  the rail becomes a grid (Combinations+More share a row, pad last for
  thumb reach). Cell size is computed in JS (cap 88 px, gaps counted);
  `?reduce=1` disables animations like prefers-reduced-motion (headless
  screenshots); `?new=1` opens the New puzzle window.

## Known problems
- Generator difficulty targeting is probabilistic: some (size, seed,
  difficulty) combinations never converge (e.g. easy at 7x7 seed 1). Tests
  use measured-good combinations; the API job retries seeds inside its
  deadline; the bundling tool tries many seeds offline.
- Logic engine tests cover technique 1 heavily; techniques 2/3 get integration
  coverage via the generator fuzz (analyzer runs them on random unique
  puzzles) and test_logic/test_helpers.
- Headless Firefox `--dump-dom` hangs on this page (setInterval polling);
  screenshots work, so DOM checks go through the API tests instead.