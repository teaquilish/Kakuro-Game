"use strict";

// Grid rendering: builds the cell divs from the server state and updates
// their classes. Every piece of game knowledge (rules, combinations,
// flags) comes from the server; this file only decides how things are
// shown: the tray-backed board (clue-less black cells show the tray),
// plainly visible clue diagonals, rounded cells with gaps, big digits,
// 3x3 notes, tinted finished runs and the small animations (all disabled
// by prefers-reduced-motion in CSS).

const Grid = (() => {
  let root = null;
  let cellEls = [];
  let builtKey = "";
  let onSelect = null;
  let flashTimer = 0;
  let lastGame = null;
  let currentCols = 1;
  let prevDigits = [];      // per-cell digit of the previous render (pop)
  let prevDone = new Set(); // cells of finished runs last render (pulse)

  function init(selectCallback) {
    onSelect = selectCallback;
    root = document.getElementById("grid");
    root.addEventListener("click", (e) => {
      const el = e.target.closest(".cell.white");
      if (!el || !onSelect) return;
      const idx = Number(el.dataset.idx);
      onSelect(idx % currentCols, Math.floor(idx / currentCols));
    });
    window.addEventListener("resize", () => fit(lastGame));
  }

  function build(game) {
    const key = game.rows + "x" + game.cols;
    if (key === builtKey) return;
    builtKey = key;
    currentCols = game.cols;
    root.textContent = "";
    cellEls = [];
    prevDigits = new Array(game.cells.length).fill(0);
    prevDone = new Set();
    root.style.setProperty("--cols", String(game.cols));
    for (let idx = 0; idx < game.cells.length; ++idx) {
      const c = game.cells[idx];
      const div = document.createElement("div");
      div.dataset.idx = String(idx);
      const r = Math.floor(idx / game.cols);
      const col = idx % game.cols;
      if (c.kind === "white") {
        div.className = "cell white";
        div.title = "row " + (r + 1) + ", column " + (col + 1);
        const digit = document.createElement("span");
        digit.className = "digit";
        div.appendChild(digit);
        const notes = document.createElement("span");
        notes.className = "notes";
        for (let d = 1; d <= 9; ++d) {
          const n = document.createElement("span");
          n.className = "note";
          n.textContent = String(d);
          notes.appendChild(n);
        }
        div.appendChild(notes);
      } else if (c.kind === "clue") {
        div.className = "cell clue";
        if (c.clueDown > 0) {
          const down = document.createElement("span");
          down.className = "clue-down";
          down.textContent = String(c.clueDown);
          div.appendChild(down);
        }
        if (c.clueAcross > 0) {
          const across = document.createElement("span");
          across.className = "clue-across";
          across.textContent = String(c.clueAcross);
          div.appendChild(across);
        }
      } else {
        // Clue-less black cells show the tray colour through them (CSS):
        // the tray groups the puzzle into one designed object without a
        // heavy black box.
        div.className = "cell black";
      }
      root.appendChild(div);
      cellEls.push(div);
    }
  }

  // Sizes the cells so the board uses the space it has. #grid is the tray:
  // its own padding (10 px desktop, 8 px phone) and the 3 px cell gaps both
  // count — (rows - 1) gaps between the cells.
  function fit(game) {
    if (!game || cellEls.length === 0) return;
    const area = document.getElementById("board-area");
    const msgs = document.getElementById("message-area");
    const gap = 3;
    const cs = window.getComputedStyle(root);
    const padX = (parseFloat(cs.paddingLeft) || 0) +
                 (parseFloat(cs.paddingRight) || 0);
    const padY = (parseFloat(cs.paddingTop) || 0) +
                 (parseFloat(cs.paddingBottom) || 0);
    const availW = Math.max(160, area.clientWidth - padX - 8 -
        gap * (game.cols - 1));
    const availH = Math.max(160, area.clientHeight - padY -
        (msgs ? msgs.offsetHeight + 14 : 0) - 8 - gap * (game.rows - 1));
    const size = Math.max(22, Math.min(88, Math.floor(Math.min(
        availW / game.cols, availH / game.rows))));
    root.style.setProperty("--cell", size + "px");
  }

  function update(game, view) {
    lastGame = game;
    const stagger = (view && view.stagger) || [];
    if (!game) {
      builtKey = "";
      cellEls = [];
      prevDigits = [];
      prevDone = new Set();
      root.textContent = "";
      root.style.removeProperty("--cols");
      root.hidden = true;  // an empty grid frame would be a stray strip
      return;
    }
    root.hidden = false;
    build(game);

    const flagged = new Set(game.flagged || []);
    const selIdx = view.selected
        ? view.selected.r * game.cols + view.selected.c : -1;
    // Highlight the runs of the selected cell (structure, not rules).
    const highlighted = new Set();
    for (const run of game.runs) {
      if (!run.cells.includes(selIdx)) continue;
      for (const ci of run.cells) highlighted.add(ci);
    }
    // Finished runs: full and the sum fits — the cells turn very light
    // green. This says the sum fits, not that the digits are correct.
    const done = new Set();
    for (const run of game.runs) {
      if (run.status !== "complete") continue;
      for (const ci of run.cells) done.add(ci);
    }

    for (let idx = 0; idx < cellEls.length; ++idx) {
      const el = cellEls[idx];
      const c = game.cells[idx];
      if (c.kind !== "white") continue;
      const digitEl = el.querySelector(".digit");
      const text = c.digit > 0 ? String(c.digit) : "";
      if (digitEl.textContent !== text && text !== "" &&
          prevDigits[idx] !== c.digit) {
        // A quick pop when a digit appears (CSS disables it for
        // reduced motion). Lazy fills arrive staggered: the typed cell
        // pops at once, the batch follows a beat later, one cell at a
        // time — the server sends the move's cells in order.
        const stIdx = stagger.indexOf(idx);
        digitEl.style.animationDelay =
            stIdx > 0 ? Math.min(stIdx, 4) * 70 + "ms" : "";
        digitEl.textContent = text;
        digitEl.classList.remove("pop");
        void digitEl.offsetWidth;  // restart the animation
        digitEl.classList.add("pop");
      } else {
        digitEl.textContent = text;
        digitEl.style.animationDelay = "";
      }
      prevDigits[idx] = c.digit;
      el.classList.toggle("filled", c.digit > 0);
      el.classList.toggle("helper", c.digit > 0 && c.helper === 1);
      // A Try-mode guess looks different: dashed underline (CSS).
      el.classList.toggle("guess", c.digit > 0 && c.try === 1);
      const noteEls = el.querySelectorAll(".note");
      for (let d = 1; d <= 9; ++d) {
        noteEls[d - 1].classList.toggle("on", (c.notes & (1 << (d - 1))) !== 0);
      }
      // A mistake gets a sign beyond color: underline (CSS) + light red.
      el.classList.toggle("flag", flagged.has(idx));
      el.classList.toggle("done", done.has(idx) && !flagged.has(idx));
      if (done.has(idx) && !prevDone.has(idx)) {
        el.classList.remove("done-pulse");
        void el.offsetWidth;
        el.classList.add("done-pulse");
      }
      el.classList.toggle("sel", idx === selIdx);
      el.classList.toggle("hl", highlighted.has(idx) && idx !== selIdx);
      el.classList.toggle("cursor", view.notesMode && idx === selIdx);
    }
    prevDone = done;
    fit(game);
  }

  // Briefly outlines cells (used to mark wrong digits after Solve).
  function flashWrong(indices) {
    if (!indices || indices.length === 0) return;
    window.clearTimeout(flashTimer);
    for (const idx of indices) {
      if (cellEls[idx]) cellEls[idx].classList.add("flag");
    }
    flashTimer = window.setTimeout(() => {
      // The next update() re-derives the classes from the server state.
    }, 2500);
  }

  return { init, update, fit, flashWrong };
})();