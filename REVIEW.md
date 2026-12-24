# Review: redesign the page (item 5)

The owner's review, kept verbatim so the design work has its source.

The owner dislikes the current look: beige everywhere, a heavy black grid, and a loose
pile of buttons that all look equally important. Do not polish the old page. Redo its
layout and style.

Feeling: calm, crisp and a little playful, like a well-made puzzle app. The board is
the star and everything else stays quiet.

Colors: light and soft. The owner's rule is: always take the lighter version of a
color, so light green instead of green, and light blue instead of blue. No strong or
dark areas in the light theme, and no beige. Only text is dark, so it stays readable.

Define the colors once as CSS variables. These are checked for contrast:

| Use                                          | Light                          | Dark     |
|----------------------------------------------|--------------------------------|----------|
| Page                                         | #F6F8FC                        | #1B1E36  |
| Panels                                       | #FFFFFF                        | #24284A  |
| White cells                                  | #FFFFFF                        | #2C315A  |
| Cell borders                                 | #C9D0EA                        | #444A7A  |
| Clue cells (light blue)                      | #D6DCF7                        | #4B5390  |
| Clue numbers                                 | #2F3560                        | #EEF0FF  |
| Player's digits, main text                   | #2F3560                        | #F1F2FA  |
| Quiet text                                   | #5F6788                        | #A9AECF  |
| Selected cell (light yellow, digit #2F3560)  | #FFE08A                        | #FFE08A  |
| Cells in the same runs                       | #FFF6D6                        | #4A4468  |
| Main button (light green, text #2F3560)      | #BDE7C9                        | #BDE7C9  |
| Finished runs (very light green)             | #E3F6E8                        | #2F5048  |
| Digits filled in by a helper                 | #2F63B8                        | #A9C8FF  |
| Mistakes, text on background (light red)     | #B03040 on #FFE1E4             | #FFB3BA on #5A2438 |

Each color has one job: yellow is where you are, green is good or the main action, red
is a mistake. Mistakes also need a sign other than color, such as an underline.

## Board

- Black cells without a clue are invisible and show the page color, so the puzzle has
  its own shape instead of sitting in a dark box.
- Clue numbers never touch the diagonal line. Make the line thin and faint.
- Slightly rounded cells with a small gap, instead of hard grid lines.
- Digits are large, about 55 percent of the cell. Notes sit in a 3x3 layout and stay
  readable.
- When a run is full and its sum is right, its cells turn very light green. This shows
  only that the sum fits, not that the digits are correct.
- The board uses the space it has. On a normal laptop screen, the whole game fits
  without scrolling.

## Layout on a computer

- Top bar: name of the current puzzle and its difficulty, the timer, a "New puzzle"
  button, and a settings button. Nothing else.
- Center: the board.
- Right side, from top to bottom: possible combinations for the selected runs, the 3x3
  number pad, a row with Notes, Erase, Undo and Redo, then Hint as the one main button
  with Check next to it.
- A "More" menu holds the rare actions: Solve, Step by step, Auto notes, Restart,
  Import, Print.
- "New puzzle" opens one window with difficulty, size, Generate, and the bundled
  puzzles as a list. This replaces the dropdowns in the top bar.

## Layout on a phone

Small top bar, board, one row of tools, number pad within reach of the thumb.
Combinations open above the pad when needed. Buttons are at least 44 px high.

## Behavior

- Hint is one button without a dropdown. The first press shows where to look, the
  second explains why, and the third fills in the digit.
- Messages appear in one fixed place near the board and never move the layout.
- Every button has hover, pressed, focused and disabled states. Active modes such as
  Notes are clearly visible.
- Small, quick animations (under 200 ms) for entering a digit and finishing a run, and
  one nice moment for winning. Turn them off when the system asks for reduced motion.
- Draw simple icons yourself as SVG. Always show a text label or tooltip with them.

You may improve on all of this if you have a better idea, but record why, and keep the
contrast at 4.5 or more for text.

Check: take screenshots of light and dark at 1366x768, 1920x1080 and 390x800, each
with an empty puzzle, a half-solved one with notes and a mistake, the "New puzzle"
window, and a win. Look at every one and list what is ugly, crowded, misaligned or
unclear. Fix it and repeat.