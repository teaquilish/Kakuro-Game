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
(empty — nothing yet)