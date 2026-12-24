# Problems log

Where problems get noted. New ones go under "New notes" (newest first):
what you saw, where (page/state), and whether it annoyed you. Each note
that would annoy a player gets its own round: measure → fix → test →
player review, then a line in PROGRESS.md and a commit, like the seven
review items.

## Known (from the finish report, 2026-12-24)
- Technique 5 (equal-length equal-sum crossing runs) is implemented and
  tested but never fires in any shipped puzzle; hard solves are carried
  by technique 4.
- Generator difficulty targeting is probabilistic: some (size, seed,
  difficulty) combinations never converge (PROGRESS.md "Known problems").
- Phone layout keeps a blank gap between the board and the controls.
- Lazy fills one level only by spec — chains are left to the player.
- Headless screenshots cannot exercise typing or the staggered Lazy pop;
  those paths rest on the API tests and code review.
- An import whose solver hits the node cap reports "unknown" instead of
  none/one/multiple — said plainly, but outside the spec's three reports.

## New notes
- 2026-12-24 (review): switching between two puzzles of the same size kept
  the clues of the first one, so the second could not be solved. The board
  was rebuilt only when its size changed (`build()` in web/grid.js). Fixed:
  the key now covers the whole layout.
- 2026-12-24 (review): blank black cells looked playable, the win card had
  no way to a new puzzle and came back on reload, the first visit was an
  empty page, and 7-9 were below the fold on a phone. Fixed; see the last
  section of REDESIGN.md.
- 2026-12-24 (player): the clue diagonal is barely visible and you can't
  tell which side of it a number stands on; the selection ring on a
  numbered (mistake) cell is weak in the dark theme. Fixed: dedicated
  --clue-line / --sel-ring colours, thicker diagonal, firmer ring;
  verified with light+dark zooms.
- 2026-12-24 (player): the whole design looks too sloppy; asked for a
  modern, clean, eye-catching redesign — a design subagent writes the
  proposal (.md only), a second subagent implements it. Done:
  REDESIGN.md ("Ink, paper, and one voltage") implemented in web/;
  two corrections applied (dark selection ring must be light — the
  doc's ink ring is ~1.1:1 on the dark mistake tint; phone top bar
  truncated "canyon" and wrapped "New puzzle" — label shortens to
  "New" under 560px). screenshot.png now shows the new design.