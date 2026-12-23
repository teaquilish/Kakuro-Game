# PROGRESS

## Current phase
Phase 1 done. Moving to Phase 2 (rules + combinations).

## Done
- Phase 0: repo, SPEC.md, PROGRESS.md, .gitignore.
- Phase 1: CMake setup (C++20, -Wall -Wextra -Wpedantic, CTest), `src/core/board.{h,cpp}`
  (cells, runs, buildRuns validation, boardToText), `src/core/parser.{h,cpp}` (full
  validation with clear messages), `tests/test_framework.h` (CHECK/CHECK_EQ/RUN_TEST,
  summary, exit code), `tests/test_parser.cpp` with the three exact spec test cases.
  All 18 parser tests pass (107 checks), build has zero warnings.

## Next step
- Phase 2: write `src/core/combinations.{h,cpp}` (9-bit digit combination masks,
  precomputed per sum/length) and `src/core/rules.{h,cpp}` (duplicate detection,
  sum-too-large, wrong full sum, completed puzzle), with tests/test_rules.cpp and
  test_combinations.cpp.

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

## Known problems
- None yet.