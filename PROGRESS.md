# PROGRESS

## Current phase
Phase 4 done. Moving to Phase 5 (helpers: logic engine, hints, position check,
solve, step-by-step solve, automatic notes).

## Done
- Phase 0: repo, SPEC.md, PROGRESS.md, .gitignore.
- Phase 1: CMake (C++20, warnings, CTest), board model, parser with full validation,
  test framework, parser tests with the three exact spec cases. 107 checks.
- Phase 2: combinations (9-bit masks, lazy table), rules (RunStatus, puzzleComplete,
  flaggedCells), tests incl. the four exact spec combination checks. 46 checks.
- Phase 3: solver (combination-mask narrowing, MRV backtracking, None/Unique/
  Multiple/Limit, node limit, stops at two solutions). 71 checks.
- Phase 4: `src/core/gamestate.{h,cpp}` — digit entry (entering a digit clears that
  cell's notes in the same move), pencil notes, unlimited undo/redo via a move
  list of CellChange batches, restart, server-driven timer, win detection with
  win time, revealed flag (solve does not count as a win), self-contained
  save/load (KAKURO1 text format with embedded puzzle). `tests/test_gamestate.cpp`
  130 checks. ctest 4/4 green, zero warnings. `DESIGN.md` written (one page:
  layout, controls, helper features, API list, 5 ranked extras, decisions).

## Next step
- Phase 5: write `src/core/logic.{h,cpp}` — the step-by-step human-technique
  engine (forced digits from run combinations, cells with one candidate, digits
  ruled out by the crossing run, naked pairs), returning cells involved + result
  + plain-language reason. Then hints (3 levels), position check, solve/step,
  auto notes, each with tests.

## Decisions
- Working directory: `/home/yurii/Documents/Kakuro_game/kakuro`. Everything stays inside it.
- OS tested on: Linux (GCC 16.2.1, CMake 4.5.2). Will confirm in README.
- git user.name is `teaquilish` (for MIT LICENSE per section 6).
- Parser: tokens must be `#`, `.`, or `D\A` with D/A decimal integers >= 1 if present
  (no leading zeros); grid max 32x32 (kMaxDim); comments `;` and blank lines skipped.
- White cells may never sit in row 0 or column 0 (no clue cell possible there); the
  parser reports this as "no across/down clue". This matches the spec's example grids.
- `boardToText` writes puzzle format only (white cells always "."), digits/notes are
  serialized separately by game state in phase 4.
- Test framework: header-only, RUN_TEST macro prints ok/FAIL per test, suite summary
  line, exit code 1 on any failure.
- Build type defaults to Release; I build with -DCMAKE_BUILD_TYPE=Debug locally.
- Combinations table: lazy singleton, all 502 subsets of size 2..9 of digits 1..9.
- RunStatus priority: Duplicate > SumTooLarge > WrongSum > Partial/Empty/Complete.
- Solver default node limit 1,000,000; MRV tie-break is first cell in scan order
  (deterministic, needed for reproducible generation).
- Game state: undo history is a vector of Move (batched CellChange); new action
  after undo truncates the redo tail; save files do not contain history (documented
  in DESIGN.md); `revealed` is sticky until restart; timer is server-driven.

## Known problems
- None yet.