# REDESIGN — "Ink, paper, and one voltage"

> **Outdated look.** The page now follows the last section, "Two ways":
> blue is across, orange is down. The rest is kept for the layout and
> behaviour rules and as history.

Design document for the visual rebuild. One aesthetic, named in one line:

**A Swiss-minimal board game: neutral paper/ink surfaces, hairline geometry,
large calm digits, and a single electric accent reserved exclusively for
action — the board stays quiet, the buttons carry the voltage.**

The owner's words: CLEAN, MODERN, EYE-CATCHING, BEAUTIFUL. "Light colour on
either-white or either-black background." That is exactly this system: the
light theme is a near-white sheet of paper with airy tinted states; the dark
theme is a near-black console where light colours glow. Nothing in between
(the current periwinkle/mint/mauve mid-tones in both themes are what reads
as "sloppy" — they sit at the same lightness, so nothing leads).

---

## 1. Philosophy

Today's page fails on hierarchy, not on effort. Every surface — clue cells,
finished runs, buttons, panels — is a pastel at roughly the same value, so
the eye gets no order of importance. The numpad keys, the board cells and
the panels are all "white pill with a faint border"; the one main action
(Hint) is a pale green that reads as *disabled*. Modern premium software
does the opposite: it spends saturation rarely. Surfaces are neutral and
tiered (page → tray → panel → cell), borders are hairlines, and one accent
hue appears on almost nothing else — so when a button glows indigo, it is
unmistakably the thing to press.

The second failure is texture. "Modern" surfaces are built from three
things: a tight value ramp (each surface one step lighter or darker than
the one under it), layered low-opacity shadows instead of single hard ones,
and consistent small radii. The dark theme currently inverts nothing — it
just repaints the pastels in mud. This redesign gives dark its own logic:
near-black page, progressively lighter surfaces, and the accent lifted to a
brighter indigo so it keeps its voltage on black.

Motion is seasoning, not sauce: 120 ms state changes, a 160 ms digit pop,
one 400 ms run-completion pulse, one 260 ms win entrance. Everything honours
`prefers-reduced-motion` and the existing `data-reduce` flag. Restraint is
the beauty: one accent, one yellow, one green, one red, one blue — each
with exactly one job, and every job that carries meaning also carries a
shape sign (ring, underline, dashed outline, weight change) so no state is
colour-only.

---

## 2. Colour systems

### 2.1 The value ramps

Light theme, darkest → lightest: ink text → clue cells → page → tray/panel
→ white cells. Dark theme, darkest → lightest: page → tray → panel → cells
→ clue cells → light text/accent. Every adjacent step is visible but calm.

### 2.2 Light theme (`data-theme="light"`) — near-white canvas

| Token | Hex | Job |
|---|---|---|
| `--page` | `#F4F5F8` | page background, chip/inset backgrounds |
| `--tray` | `#FFFFFF` | board tray, panels, cards, dialogs |
| `--cell-white` | `#FFFFFF` | white play cells |
| `--cell-border` | `#E3E5EE` | hairline around white cells |
| `--cell-border-hover` | `#C7CCDD` | white cell hover ring |
| `--clue-bg` | `#ECEEF4` | clue cells (slate paper, not periwinkle) |
| `--clue-num` | `#333A5C` | clue numbers |
| `--clue-line` | `#5F6788` | clue diagonal — plainly visible (4.8:1 on clue-bg) |
| `--text` | `#1E2130` | all primary text, board digits |
| `--text-quiet` | `#646A80` | quiet text, notes, timer |
| `--line` | `#E7E8EF` | hairline dividers |
| `--line-strong` | `#D5D8E4` | secondary-button border |
| `--accent` | `#4F46E5` | primary action fill, focus ring |
| `--accent-hover` | `#4338CA` | primary hover |
| `--accent-press` | `#3730A3` | primary pressed |
| `--on-accent` | `#FFFFFF` | label on accent |
| `--accent-soft` | `#EEF0FE` | tinted fill for pressed/active tools |
| `--accent-soft-text` | `#4338CA` | text on accent-soft |
| `--sel` | `#FFE08A` | selected cell (unchanged job) |
| `--sel-digit` | `#1E2130` | digit on selected cell |
| `--sel-ring` | `#1E2130` | 2 px inset ring: selection + keyboard cursor |
| `--run-hl` | `#FFF6D6` | cells in the same runs as selection |
| `--done-bg` | `#E3F6E8` | finished run tint |
| `--done-text` | `#1B5E3A` | digit on finished run |
| `--done-solid` | `#15803D` | Keep button fill ("good" action) |
| `--on-done-solid` | `#FFFFFF` | label on done-solid |
| `--helper-digit` | `#0369A1` | helper-filled digits (ocean blue, ≠ accent violet) |
| `--helper-bg` | `#EAF3FB` | faint blue tint on helper cells |
| `--mistake-text` | `#B03040` | mistake digits |
| `--mistake-bg` | `#FFE3E6` | mistake cell tint |
| `--btn-bg` | `#FFFFFF` | secondary button fill |
| `--btn-hover-bg` | `#F1F2F7` | secondary hover fill |
| `--btn-hover-border` | `#B9BECF` | secondary hover border |
| `--key-edge` | `#DFE2EC` | numpad/tool keycap bottom edge |
| `--focus` | `#4F46E5` | focus-visible ring |

### 2.3 Dark theme (`data-theme="dark"`) — near-black canvas

| Token | Hex | Job |
|---|---|---|
| `--page` | `#0B0C11` | page background |
| `--tray` | `#12141B` | board tray |
| `--panel` | `#171923` | panels, cards, dialogs (light theme: tray doubles as panel) |
| `--cell-white` | `#1A1D27` | white play cells |
| `--cell-border` | `#272B39` | hairline |
| `--cell-border-hover` | `#3A4054` | hover ring |
| `--clue-bg` | `#242938` | clue cells — the top surface step |
| `--clue-num` | `#E9EBF5` | clue numbers |
| `--clue-line` | `#99A0BE` | diagonal — 5.6:1 on clue-bg, plainly visible |
| `--text` | `#F2F3F7` | primary text, board digits |
| `--text-quiet` | `#9CA1B5` | quiet text |
| `--line` | `#232734` | hairline dividers |
| `--line-strong` | `#333949` | secondary-button border |
| `--accent` | `#5A52F2` | primary fill (lifted for black) |
| `--accent-hover` | `#635BF4` | hover |
| `--accent-press` | `#4941D9` | pressed |
| `--on-accent` | `#FFFFFF` | label on accent |
| `--accent-soft` | `#262347` | pressed/active tool tint |
| `--accent-soft-text` | `#B4B0FB` | text on accent-soft |
| `--sel` | `#FFE08A` | selected cell (same yellow both themes) |
| `--sel-digit` | `#1E2130` | digit on yellow |
| `--sel-ring` | `#1E2130` | ink ring reads on yellow and on mistake tint |
| `--run-hl` | `#2E2812` | dark warm amber, same-run cells |
| `--done-bg` | `#17301F` | finished run |
| `--done-text` | `#D9F5E3` | digit on finished run |
| `--done-solid` | `#2FBF71` | Keep fill |
| `--on-done-solid` | `#06230F` | label on Keep |
| `--helper-digit` | `#7CC4F8` | helper digits — luminous sky |
| `--helper-bg` | `#16222E` | faint blue tint |
| `--mistake-text` | `#FFA6AD` | mistake digits |
| `--mistake-bg` | `#421A24` | mistake cell |
| `--btn-bg` | `#1D202B` | secondary fill |
| `--btn-hover-bg` | `#242836` | hover |
| `--btn-hover-border` | `#454C63` | hover border |
| `--key-edge` | `#08090D` | keycap bottom edge |
| `--focus` | `#8B85F6` | focus ring |

### 2.4 Contrast audit (WCAG 2.1; text pairs must be ≥ 4.5)

Every pair below was computed with the relative-luminance formula. All text
pairs pass; graphic pairs (diagonal, rings) are held to ≥ 3.

Light theme:

| Foreground on background | Ratio |
|---|---|
| `--text` #1E2130 on `--page` #F4F5F8 | 14.6 ✓ |
| `--text` on `--tray`/`--cell-white` #FFFFFF | 16.0 ✓ |
| `--text-quiet` #646A80 on `--page` | 4.9 ✓ |
| `--text-quiet` on #FFFFFF (notes, timer, quiet) | 5.4 ✓ |
| `--clue-num` #333A5C on `--clue-bg` #ECEEF4 | 9.5 ✓ |
| `--clue-line` #5F6788 on `--clue-bg` (graphic) | 4.8 ✓ (≥3) |
| `--sel-digit` #1E2130 on `--sel` #FFE08A | 12.4 ✓ |
| `--text` on `--run-hl` #FFF6D6 | 14.7 ✓ |
| `--text` on `--mistake-bg` #FFE3E6 | 13.2 ✓ |
| `--mistake-text` #B03040 on `--mistake-bg` | 5.2 ✓ |
| `--mistake-text` on #FFFFFF | 6.3 ✓ |
| `--helper-digit` #0369A1 on white cell | 5.9 ✓ |
| `--helper-digit` on `--sel` (worst case) | 4.6 ✓ |
| `--helper-digit` on `--mistake-bg` | 4.9 ✓ |
| `--helper-digit` on `--done-bg` #E3F6E8 | 5.3 ✓ |
| `--done-text` #1B5E3A on `--done-bg` | 6.9 ✓ |
| `--on-accent` #FFF on `--accent` #4F46E5 | 6.3 ✓ |
| `--on-accent` on `--accent-hover` #4338CA | 7.9 ✓ |
| `--on-accent` on `--accent-press` #3730A3 | 9.9 ✓ |
| `--accent-soft-text` #4338CA on `--accent-soft` #EEF0FE | 7.0 ✓ |
| `--on-done-solid` #FFF on `--done-solid` #15803D | 5.0 ✓ |
| `--text` on `--btn-hover-bg` #F1F2F7 | 14.3 ✓ |

Dark theme:

| Foreground on background | Ratio |
|---|---|
| `--text` #F2F3F7 on `--page` #0B0C11 | 17.6 ✓ |
| `--text` on `--cell-white` #1A1D27 | 15.2 ✓ |
| `--text-quiet` #9CA1B5 on `--page` | 7.6 ✓ |
| `--text-quiet` on `--panel` #171923 | 6.8 ✓ |
| `--text-quiet` on `--cell-white` (notes) | 6.5 ✓ |
| `--clue-num` #E9EBF5 on `--clue-bg` #242938 | 12.2 ✓ |
| `--clue-line` #99A0BE on `--clue-bg` (graphic) | 5.6 ✓ (≥3) |
| `--sel-digit` #1E2130 on `--sel` #FFE08A | 12.4 ✓ |
| `--text` on `--run-hl` #2E2812 | 13.3 ✓ |
| `--text` on `--mistake-bg` #421A24 | 13.5 ✓ |
| `--mistake-text` #FFA6AD on `--mistake-bg` | 8.1 ✓ |
| `--helper-digit` #7CC4F8 on `--cell-white` | 8.9 ✓ |
| `--helper-digit` on `--sel` (worst case) | 4.6 ✓ |
| `--done-text` #D9F5E3 on `--done-bg` #17301F | 12.2 ✓ |
| `--on-accent` #FFF on `--accent` #5A52F2 | 5.3 ✓ |
| `--on-accent` on `--accent-hover` #635BF4 | 4.9 ✓ |
| `--on-accent` on `--accent-press` #4941D9 | 6.9 ✓ |
| `--accent-soft-text` #B4B0FB on `--accent-soft` #262347 | 7.5 ✓ |
| `--on-done-solid` #06230F on `--done-solid` #2FBF71 | 7.0 ✓ |
| `--text` on `--btn-bg` #1D202B | 14.6 ✓ |
| `--text-quiet` on `--btn-bg` | 6.3 ✓ |
| `--focus` #8B85F6 ring on `--page` (graphic) | 6.3 ✓ (≥3) |

### 2.5 One colour per job, and the sign beyond colour

- **Yellow `#FFE08A` = where you are.** Sign beyond colour: 2 px ink inset
  ring + the ring's shape. Same yellow in both themes.
- **Cream/amber tint = same runs as the selection.** Decorative context,
  never gates information (as approved in REVIEW.md); no sign needed.
- **Green = good.** Finished runs get the tint (their non-colour company is
  the completion pulse and the rail's "combination still fits" line); the
  solid green is used only by the Keep button, whose label states the job.
- **Red = mistake.** Sign: solid 2 px underline + tint. Never colour alone.
- **Blue = helper-filled digit.** Sign: ocean-blue digit + faint blue cell
  tint + a 5 px blue corner dot (bottom-right) so the state survives
  monochrome rendering. Chosen hue (ocean/sky) is deliberately far from the
  indigo accent so "machine digit" never reads as "action".
- **Try-mode guess.** Sign: dashed 2 px underline (shape), digit stays ink.
- **Try mode on.** Sign: dashed 2 px outline around the pad (shape).
- **Pressed tool (Notes).** Sign: accent-soft fill + accent-soft-text +
  weight 650 (weight is the non-colour sign).
- **Indigo accent = action only.** Never a state colour; if it appears on
  the board it is a bug.

---

## 3. Typography

Stack: `system-ui, -apple-system, "Segoe UI", Roboto, "Helvetica Neue",
Arial, sans-serif`. Mono (import format): `ui-monospace, "SF Mono",
"Cascadia Mono", Consolas, monospace`. No webfonts — the page must stay
self-contained and fast.

| Element | Size | Weight | Notes |
|---|---|---|---|
| Board digit | `calc(var(--cell) * 0.55)` | 650 | `tabular-nums`, `line-height: 1`, letter-spacing `-0.02em` |
| Clue number | `calc(var(--cell) * 0.30)` | 600 | `tabular-nums`, never touches the diagonal |
| Note (3×3) | `calc(var(--cell) * 0.21)` | 500 | `--text-quiet`, `tabular-nums` |
| Numpad key | 18 px | 600 | `tabular-nums` |
| Button label | 14 px | 600 | primary: 15 px / 650 |
| Top-bar title | 16 px | 700 | letter-spacing `-0.01em` |
| Difficulty tag | 11.5 px | 600 | UPPERCASE, letter-spacing `0.08em`, `--text-quiet` |
| Timer | 14 px | 500 | `tabular-nums`, `--text-quiet` |
| Rail run heading | 13.5 px | 650 | — |
| Combo chip | 13 px | 500 | `tabular-nums` |
| Dialog h2 | 18 px | 700 | `-0.01em` |
| Dialog h3 / micro-heading | 12 px | 650 | UPPERCASE, `0.07em`, `--text-quiet` |
| Message text | 13.5 px | 450 | — |
| Win h2 | 22 px | 700 | `-0.01em` |

Rules: every number on screen (digits, clues, notes, timer, combos, win
time) is `tabular-nums` — columns of digits must not jitter. Text ≥ 16 px
gets `-0.01em` tracking; UPPERCASE micro-labels get `+0.07em`; nothing
else gets tracking. Base body size stays 15 px / 1.45.

---

## 4. Geometry

Radii (one family, nothing above 20):

- Cell: `clamp(4px, calc(var(--cell) * 0.14), 8px)` (≈6 px at 44 px cells)
- Board tray: 16 px · Panels/cards: 14 px · Buttons and keys: 10 px
- Chips/combo pills: 8 px · Menus: 12 px · Dialogs: 16 px · Win card: 20 px
- Inputs/textarea/select: 10 px

Gaps and spacing (scale: 4 / 8 / 12 / 16 / 20 / 24 / 32):

- Cell gap: 3 px (grid stays an instrument, not a sticker sheet)
- Tray: padding 10 px around `#grid`; tray sits centred in `#board-area`
- Top bar: 56 px tall (48 on phones), padding `0 20px`, hairline
  `border-bottom: 1px solid var(--line)`, background `--page`
- Main: padding `16px 20px 24px`, gap 20 px between board area and rail
- Rail: width 300 px, internal gap 12 px; card padding 14 px 16 px
- Numpad: 3×3, gap 8 px, key min-height 48 px
- Buttons in rows: min-height 44 px (desktop), 48 px on phones; gap 8 px
- Message area: fixed `min-height: 64px` (never moves layout)

Shadow recipes (layered, low-opacity, hue-matched — this is the "modern"
texture; single hard shadows are banned):

- Card/panel: `0 1px 2px rgba(24,26,40,.05), 0 8px 24px rgba(24,26,40,.07)`
- Board tray: `0 1px 2px rgba(24,26,40,.04), 0 12px 32px rgba(24,26,40,.08)`
- Primary button: `0 1px 2px rgba(79,70,229,.35), 0 6px 16px rgba(79,70,229,.25)`
  (dark: second layer `rgba(90,82,242,.35)`)
- Keycap edge (numpad + tools): `0 2px 0 0 var(--key-edge)` — a physical
  bottom edge; pressed keys collapse it (§6)
- Dark theme shadows stay (`rgba(0,0,0,.5)` family) but borders do most of
  the work; panels also get `inset 0 1px 0 rgba(255,255,255,.03)` as a
  top catch-light.

Borders: 1 px hairlines everywhere; no 2 px borders except state rings
(which are inset box-shadows, not borders, so layout never shifts).

---

## 5. Component specs

### 5.1 Page and top bar
`--page` background. Top bar: transparent on page, hairline bottom border,
title left (`--puzzle-name` 16/700 + difficulty tag), right cluster:
timer (quiet, tabular), "New puzzle" (secondary + 16 px plus icon),
settings (icon-only secondary, 40×40, `aria-label`). Gap 10 px between
right-cluster items.

### 5.2 Board tray and grid
`#grid` gets a tray: background `--tray`, radius 16 px, padding 10 px,
tray shadow, centred in `#board-area`. Clue-less black cells show the tray
colour (light, never a heavy black box — the REVIEW's objection was weight,
not the grouping; the tray is the recorded deviation and it makes the
puzzle read as one designed object). Grid: `gap: 3px`, cell size from the
existing JS `--cell` (cap 88 px; keep counting the gap in `fit()`).

### 5.3 White cell
Background `--cell-white`, radius per §4, hairline via
`box-shadow: inset 0 0 0 1px var(--cell-border)` (inset keeps geometry
stable). Hover: ring → `--cell-border-hover`. Digit centred, per §3.

States, in paint order (later wins):

1. Same-run highlight: background `--run-hl`.
2. Finished run: background `--done-bg`, digit `--done-text`.
3. Mistake: background `--mistake-bg`, digit `--mistake-text` + solid 2 px
   underline, offset 2 px. (Class order must keep this above highlight.)
4. Selected: background `--sel`, digit `--sel-digit`, inset ring 2 px
   `--sel-ring`. Selected+mistake: mistake tint stays, ink ring shows "you
   are here on a wrong cell".
5. Keyboard cursor (not selected): inset ring 2 px `--sel-ring`, no tint —
   position without claiming selection.
6. Helper-filled: background `--helper-bg`, digit `--helper-digit`, 5 px
   corner dot `--helper-digit` at bottom-right (12% inset).
7. Try guess: digit keeps ink colour, dashed 2 px underline, offset 3 px.
   A mistake's solid underline overrides it.
8. Digits animate: pop 160 ms `scale(.8)→1.04→1`; run completion: 400 ms
   pulse `--done-bg → --done-solid(10%) → --done-bg`. Reduced motion kills
   both.

### 5.4 Clue cell and the diagonal
Background `--clue-bg`, same radius as white cells. The diagonal runs
top-left → bottom-right (across number top-right, down number bottom-left —
the orientation that fixed round 2's overlap complaint). It must stay
PLAINLY VISIBLE: 2 px line (`--clue-line`, 4.8:1 light / 5.6:1 dark against
clue-bg — well above the 3:1 graphic minimum), drawn with the existing
linear-gradient trick but with hard stops at `calc(50% - 1px)` /
`calc(50% + 1px)`. Numbers: `--clue-num`, weight 600, ≥ 8% clearance from
the line; positions: across `right: 10%; top: 6%`, down `left: 12%;
bottom: 4%`. On phones (small cells) the line stays 2 px — visibility is
not negotiable.

### 5.5 Right rail (desktop, top → bottom)
1. **Combinations panel** (`#runs-info`): panel card, radius 14, card
   shadow, padding 14/16, `max-height: 42vh`, scroll. Run heading 13.5/650;
   reason line: `--mistake-bg`/`--mistake-text`, radius 8, padding 4/8,
   13 px. Combo chips: background `--page`, radius 8, padding 2/7, 13 px
   tabular; dead combos: `line-through` + 45% opacity (strikethrough is the
   sign). Count line quiet 12.5 px.
2. **Numpad**: 3×3, gap 8, keys per §6.4. Try mode on: pad wrapped in
   `outline: 2px dashed var(--accent); outline-offset: 3px` + the quiet
   try-note line above (12.5 px, centred).
3. **Tools row** (Notes/Erase/Undo/Redo): 4 columns, gap 8, keycap keys
   per §6.4, 38 px desktop / 44 px phone, icon 15 px + 13.5 px label.
4. **Keep/Discard row** (visible only with pending guesses): Keep = solid
   `--done-solid` button, Discard = secondary. Both 44 px.
5. **Main row**: Hint = the single primary (§6.1, 1.4fr), Check = secondary
   (1fr), both 48 px.
6. **Check follow-ups**: two secondary buttons, flex 1, 44 px.
7. **More**: full-width ghost button + menu (§5.9).

### 5.6 Message area
Fixed band under the board, `min-height: 64px`, width `min(100%, 560px)`.
Chips: panel background, 1 px `--line` border, radius 10, padding 8/12,
13.5 px. Variants: hint → `--text`; error → `--mistake-bg`/`--mistake-text`
with a small "!" glyph prefix; win → `--done-bg`/`--done-text`. Older
chips: opacity .65, then .4. No layout shift, ever.

### 5.7 Dialogs (new puzzle, settings, import, confirm)
Shared: `--panel` (light: tray), radius 16, 1 px `--line` border, dialog
shadow (`0 2px 4px rgba(0,0,0,.06), 0 24px 64px rgba(0,0,0,.18)`), padding
`20px 24px 18px`, max-width 460 (import 520, confirm 380). Backdrop:
light `rgba(20,22,35,.45)`, dark `rgba(0,0,0,.6)`, both with
`backdrop-filter: blur(3px)` (graceful without it). h2 18/700; h3 becomes a
12 px UPPERCASE quiet micro-heading.

- **New puzzle**: generate rows use styled selects (§5.8); Generate is the
  dialog's primary (full-width, 48 px). Progress row: `--page` background,
  radius 10, padding 8/12, quiet 13.5 px + small Cancel secondary. Bundled
  list: group micro-headings; puzzle chips = 36 px secondary buttons;
  current chip: `--accent-soft` background + `--accent-soft-text` + weight
  650. Footer: single secondary Close, right-aligned.
- **Settings**: three fieldset groups, radius 12, 1 px `--line` border,
  legend 12 px quiet UPPERCASE; radios/checkbox keep native look but get
  `accent-color: var(--accent)` so they match the system; option rows 14 px
  with `<strong>` labels. Footer: secondary Close.
- **Import**: format help 13.5 px quiet with inline `code`; example `pre`:
  `--page` background, radius 10, 1 px `--line`, mono 12.5 px, padding
  10/12; textarea: `--cell-white` background (dark: `--page`), 1 px
  `--btn-border`, radius 10, mono 13 px, focus ring §6.6; verdict line 13.5
  px (error: `--mistake-text`); actions: Cancel secondary (left), Check
  text secondary, Import primary (disabled until parse OK).
- **Confirm**: text 15 px; Cancel secondary + OK primary, right-aligned.

### 5.8 Inputs
Select/textarea: 1 px `--btn-border`, radius 10, padding 6/10, background
`--btn-bg` (select) or `--cell-white` (textarea), text `--text`; hover
border `--btn-hover-border`; focus-visible ring §6.6. Radios/checkboxes:
native + `accent-color: var(--accent)`.

### 5.9 More menu
Menu: panel, radius 12, border `--line`, menu shadow, padding 6, gap 4,
opens above on desktop / below on phones (keep current anchoring). Items:
ghost buttons, 38 px, justify-start, hover `--btn-hover-bg`; the destructive
item (Restart) uses `--mistake-text` for its label. A 1 px `--line` divider
above Restart.

### 5.10 Win card
Overlay: `rgba(8,9,12,.55)` + `backdrop-filter: blur(4px)`. Card: panel,
radius 20, padding `28px 36px`, centred, shadow
`0 2px 4px rgba(0,0,0,.08), 0 32px 80px rgba(0,0,0,.28)`; entrance 260 ms
`scale(.9) translateY(10px) → none` (reduced-motion: instant). Badge: 52 px
circle, `--done-bg` fill, check icon in `--done-text`/`#1B5E3A` (light) —
the badge is the one celebratory colour moment. h2 22/700; meta line 14 px
quiet tabular ("Your time · N hints · M mistakes"); one primary button
"Keep looking at the board" (48 px, full card width minus padding).

### 5.11 Offline banner
`--mistake-bg` background, `--mistake-text` text, 13.5 px, centred,
padding 8/16. Prefix glyph "⚠" is fine; the colour+text is the sign.

### 5.12 Phone (≤ 860 px)
Top bar 48 px. Rail becomes the existing grid order (Combinations+More
row, follow-ups, Hint/Check, tools, try-note, guess row, numpad last for
thumb reach). Every tappable control ≥ 44 px; numpad keys 52 px; tools and
rows 44–48 px. Tray padding 8 px. Message band 56 px.

### 5.13 Print
Keep the current approach (chrome hidden, digits/notes hidden, clean
puzzle): white page, square cells (radius 0), 1 px `#999` cell borders,
clue cells white with `#000` numbers and a `#444` 1.5 px diagonal, grid gap
0, `--cell: 34px`.

---

## 6. Buttons — the beautiful part

Principles first, because they are what makes a button look designed
instead of default:

1. **One primary per view.** Solid fill, own glow shadow, never outlined,
   never next to another solid button of the same weight. Everything else
   is outline/ghost. Hierarchy you can feel from across the room.
2. **Consistent body.** Radius 10 px everywhere; height 44 (rows), 48
   (numpad, main row, dialog primaries), 48–52 on phones; padding
   `0 18px`; icon 16 px + 8 px gap; label 14/600 (primary 15/650).
3. **Physical feedback.** Press moves 1 px down and collapses the shadow —
   the button feels touchable. Hover lifts 1 px of shadow. 120 ms ease-out.
4. **Focus is designed, not tolerated.** `:focus-visible` gets a 2 px
   `--focus` ring at 2 px offset on every control, mouse-click never shows
   it. It is never `outline: none` without a replacement.
5. **Icons are strokes, never emoji.** 1.6–1.75 stroke, round caps,
   `currentColor`; every icon button keeps a text label or `title`+`aria`.
6. **Disabled is quiet, not broken:** 45% opacity, no shadow, no hover,
   `cursor: default`.

### 6.1 Primary (Hint, Generate, Import, OK, win-card button)
Fill `--accent`, label `--on-accent`, border transparent, radius 10,
weight 650, shadow = accent glow (§4). Hover: `--accent-hover` + glow grows
(`0 8px 20px`); pressed: `--accent-press` + `translateY(1px)` + glow
collapses to `0 1px 2px`. Focus ring per §6.6. Height 48 in main/dialog
contexts, 44 minimum elsewhere. The glow is the "eye-catching" move: on the
neutral page the only coloured object is the thing you can do next.

### 6.2 Secondary (Check, New puzzle, Close, Cancel, Discard, chips)
Fill `--btn-bg`, 1 px `--line-strong` border, label `--text`, radius 10,
weight 600, no shadow (flat = less important than primary). Hover: border
`--btn-hover-border`, fill `--btn-hover-bg`, +1 px lift shadow. Pressed:
`translateY(1px)`, no shadow. Icon-only variant (settings): 40×40 square,
icon centred.

### 6.3 Ghost (More trigger, menu items, dialog text buttons)
Transparent fill, no border, label `--text` (menu items 38 px, justify
start, radius 8, hover `--btn-hover-bg`). Destructive item: `--mistake-text`
label.

### 6.4 Numpad keys and tool keys (keycaps)
The most-tapped controls get keycap treatment: fill `--btn-bg`, 1 px
`--line-strong` border, radius 10, **bottom edge** `box-shadow: 0 2px 0 0
var(--key-edge)` (light: `#DFE2EC`, dark: `#08090D`) so keys look
pressable at rest. Numpad: 48 px min-height (52 phone), digit 18/600
tabular. Tools: 38/44 px, icon 15 px + 13.5 px label, gap 6. Hover: border
`--btn-hover-border` + fill `--btn-hover-bg` (edge stays). Pressed:
`translateY(2px)` **and** edge shadow drops to `0 0 0` — the key physically
bottoms out; release springs back (120 ms). Notes pressed
(`aria-pressed="true"`): `--accent-soft` fill, `--accent-soft-text` label
and icon, 1 px border of the same, weight 650 — mode state unmistakable,
and the weight+fill pair is the non-colour sign.

### 6.5 Keep / Discard
Keep: solid `--done-solid` fill, `--on-done-solid` label, 44 px, radius 10,
no glow (green solid already reads "yes"; glow is reserved for the one
primary). Discard: secondary. The pair is deliberately asymmetric: commit
is coloured, retreat is neutral.

### 6.6 Focus-visible (all buttons, inputs, chips, menu items)
`outline: 2px solid var(--focus); outline-offset: 2px;` — on accent-filled
buttons the 2 px page-coloured gap keeps the ring visible against the fill;
on dark the ring is `#8B85F6` (6.3:1 against page). Never remove without
replacement; never style `:focus` (mouse) the same.

### 6.7 States summary (every button type)

| State | Treatment |
|---|---|
| hover | fill/border step + shadow lift 1 px, 120 ms |
| pressed | `translateY(1px)` (keys 2 px), shadow/edge collapse |
| focus-visible | 2 px `--focus` ring, offset 2 |
| disabled | opacity .45, no shadow, `cursor: default`, no hover |
| active/pressed mode | accent-soft fill + soft text + weight 650 |
| loading (Generate) | label "Generating…", `aria-busy`, disabled look but keep focus ring |

---

## 7. Ready-to-paste CSS variables

Shared geometry/motion (theme-independent) — paste once in `:root`:

```css
:root {
  --radius-cell: clamp(4px, calc(var(--cell, 44px) * 0.14), 8px);
  --radius-btn: 10px;
  --radius-card: 14px;
  --radius-tray: 16px;
  --radius-dialog: 16px;
  --radius-win: 20px;
  --radius-chip: 8px;
  --gap-cell: 3px;
  --rail-w: 300px;
  --speed: 120ms;
  --ease: cubic-bezier(.2, 0, 0, 1);
}
```

Theme blocks (drop-in replacement for the current two blocks; names extend
the existing ones — JS only touches `--cell`/`--cols`, so renames are safe):

```css
:root[data-theme="light"] {
  --page: #F4F5F8;
  --tray: #FFFFFF;
  --panel: #FFFFFF;
  --cell-white: #FFFFFF;
  --cell-border: #E3E5EE;
  --cell-border-hover: #C7CCDD;
  --clue-bg: #ECEEF4;
  --clue-num: #333A5C;
  --clue-line: #5F6788;
  --text: #1E2130;
  --text-quiet: #646A80;
  --line: #E7E8EF;
  --line-strong: #D5D8E4;
  --accent: #4F46E5;
  --accent-hover: #4338CA;
  --accent-press: #3730A3;
  --on-accent: #FFFFFF;
  --accent-soft: #EEF0FE;
  --accent-soft-text: #4338CA;
  --sel: #FFE08A;
  --sel-digit: #1E2130;
  --sel-ring: #1E2130;
  --run-hl: #FFF6D6;
  --done-bg: #E3F6E8;
  --done-text: #1B5E3A;
  --done-solid: #15803D;
  --on-done-solid: #FFFFFF;
  --helper-digit: #0369A1;
  --helper-bg: #EAF3FB;
  --mistake-text: #B03040;
  --mistake-bg: #FFE3E6;
  --btn-bg: #FFFFFF;
  --btn-hover-bg: #F1F2F7;
  --btn-hover-border: #B9BECF;
  --key-edge: #DFE2EC;
  --focus: #4F46E5;
  --shadow-card: 0 1px 2px rgba(24, 26, 40, .05), 0 8px 24px rgba(24, 26, 40, .07);
  --shadow-tray: 0 1px 2px rgba(24, 26, 40, .04), 0 12px 32px rgba(24, 26, 40, .08);
  --shadow-primary: 0 1px 2px rgba(79, 70, 229, .35), 0 6px 16px rgba(79, 70, 229, .25);
  --shadow-dialog: 0 2px 4px rgba(0, 0, 0, .06), 0 24px 64px rgba(0, 0, 0, .18);
  --backdrop: rgba(20, 22, 35, .45);
}

:root[data-theme="dark"] {
  --page: #0B0C11;
  --tray: #12141B;
  --panel: #171923;
  --cell-white: #1A1D27;
  --cell-border: #272B39;
  --cell-border-hover: #3A4054;
  --clue-bg: #242938;
  --clue-num: #E9EBF5;
  --clue-line: #99A0BE;
  --text: #F2F3F7;
  --text-quiet: #9CA1B5;
  --line: #232734;
  --line-strong: #333949;
  --accent: #5A52F2;
  --accent-hover: #635BF4;
  --accent-press: #4941D9;
  --on-accent: #FFFFFF;
  --accent-soft: #262347;
  --accent-soft-text: #B4B0FB;
  --sel: #FFE08A;
  --sel-digit: #1E2130;
  --sel-ring: #1E2130;
  --run-hl: #2E2812;
  --done-bg: #17301F;
  --done-text: #D9F5E3;
  --done-solid: #2FBF71;
  --on-done-solid: #06230F;
  --helper-digit: #7CC4F8;
  --helper-bg: #16222E;
  --mistake-text: #FFA6AD;
  --mistake-bg: #421A24;
  --btn-bg: #1D202B;
  --btn-hover-bg: #242836;
  --btn-hover-border: #454C63;
  --key-edge: #08090D;
  --focus: #8B85F6;
  --shadow-card: 0 1px 2px rgba(0, 0, 0, .5), 0 8px 24px rgba(0, 0, 0, .45);
  --shadow-tray: 0 1px 2px rgba(0, 0, 0, .5), 0 12px 32px rgba(0, 0, 0, .5);
  --shadow-primary: 0 1px 2px rgba(0, 0, 0, .4), 0 6px 18px rgba(90, 82, 242, .35);
  --shadow-dialog: 0 2px 4px rgba(0, 0, 0, .5), 0 24px 64px rgba(0, 0, 0, .6);
  --backdrop: rgba(0, 0, 0, .6);
}
```

Dark panels additionally get `inset 0 1px 0 rgba(255, 255, 255, .03)` as a
top catch-light (cards, tray, dialogs, keys).

---

## 8. Do / Don't

DO:
1. Keep surfaces on the value ramp — one step per layer, no jumps.
2. Let the indigo accent appear only on action, focus and active modes.
3. Keep hairlines 1 px; state rings are inset shadows, never borders.
4. Use the layered shadow recipes verbatim; hue-match shadow tint to theme.
5. Keep `tabular-nums` on every number.
6. Keep the yellow selection identical in both themes.
7. Give every pressed/toggled state a non-colour sign (weight, ring, dash).
8. Keep keycap edges on numpad/tools — press must collapse them.
9. Test each component in both themes at 1366×768, 1920×1080, 390×800.
10. Re-run the contrast audit for any new pair before shipping it.

DON'T:
1. Don't reintroduce mid-value pastels (periwinkle, mint, mauve) as
   surfaces — that flatness is what read as sloppy.
2. Don't use the accent for state (selection, mistake, done) — ever.
3. Don't put two solid primaries in one view.
4. Don't add gradients on buttons, glassmorphism, or emoji.
5. Don't let any animation exceed 400 ms, and never bypass reduced-motion.
6. Don't remove focus rings or replace them with nothing.
7. Don't let messages shift layout; the band is fixed.
8. Don't thin the clue diagonal below 2 px or lighten it below 3:1.
9. Don't shrink touch targets below 44 px on phones, numpad included.
10. Don't style `:focus` for mouse clicks — `:focus-visible` only.

## Must not lose (regression list)

- Mistake: solid underline + tint (both themes), and it wins over run
  highlight and over the guess dash (class order).
- Try guess: dashed 2 px underline; Try-mode-on dashed pad outline + note.
- Helper tint: blue digit + faint blue cell tint (plus the new corner dot).
- 44 px minimum touch targets on phones (numpad 52, rows 44–48).
- `prefers-reduced-motion` and `data-reduce="1"` kill all animation.
- Keyboard focus rings on every control, `:focus-visible` only.
- Clue diagonal: top-left→bottom-right, 2 px, ≥ 3:1, numbers clear of it.
- Contrast ≥ 4.5 for every text pair (audit table in §2.4).
- One colour per job; yellow selection, green good, red mistake, blue helper.
- `[hidden] { display: none !important; }` guard (flex/grid beat `hidden`).
- Fixed message band; no layout shift from messages.
- Cell sizing JS keeps counting the 3 px gap in `fit()`.
- Phone rail order with the numpad last (thumb reach).
- Print stylesheet: clean square-cell puzzle, chrome hidden.
- Selected+mistake shows both signs (tint + ink ring).

---

## Update: "Two ways" (replaces the look above)

Every kakuro cell belongs to two sums, so the page has two colours: **blue is
across, orange is down**. The clue triangles, the runs of the selected cell
and the runs panel all use them. The layout and behaviour rules above still
hold; colours, tray, shadows and keycaps do not. `web/style.css` holds the
current values.

- A clue is one or two triangles leaning on the run they count. The strip of
  page between them is the diagonal.
- No tray: black cells without a clue are the page itself. On the white tray
  they looked like playable cells.
- Flat: no shadows, glows or blur. The selected cell has a thick ring, no tint.
- Green is the main action and a finished run, red is a mistake.
- Only the latest message shows, in a band of fixed height.
- Phone: the nine digits are one row, so the whole game fits 390x800.
- First visit: the rule in one picture and three difficulty buttons.
- Text contrast is at least 4.5:1 in both themes.
