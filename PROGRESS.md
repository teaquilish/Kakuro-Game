# PROGRESS

## Current phase
Phase 3 done. Moving to Phase 4 (game state and design).

## Done
- Phase 0: repo, SPEC.md, PROGRESS.md, .gitignore.
- Phase 1: CMake (C++20, warnings, CTest), board model, parser with full validation,
  test framework, parser tests with the three exact spec cases. 107 checks.
- Phase 2: combinations (9-bit masks, lazy table), rules (RunStatus, puzzleComplete,
  flaggedCells), tests incl. the four exact spec combination checks. 46 checks.
- Phase 3: `src/core/solver.{h,cpp}` — combination-mask candidate narrowing, MRV
  backtracking, incremental propagation with assign/undo, results
  None/Unique/Multiple/Limit (Limit is its own result, never Unique), node limit,
  stops after two solutions, entered digits stay fixed, input board untouched.
  `tests/test_solver.cpp`: spec unique/multiple/invalid cases, partial entry,
  silently-wrong digit, limit behaviour, solution validity. 71 checks.
  ctest 3/3 green, zero warnings.
- Fixed during phase 3: acrossRunOf/downRunOf now index the unified runs() vector;
  solver folds entered digits into run state before searching.

## Next step
- Phase 4: write `src/core/gamestate.{h,cpp}` — digit entry, pencil notes, unlimited
  undo/redo, restart, timer, save/load of a game in progress — plus
  tests/test_gamestate.cpp. Then DESIGN.md (one page: layout, helper features,
  up to 5 ranked extras).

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

## Known problems
- None yet.