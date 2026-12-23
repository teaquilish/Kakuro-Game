"use strict";

// Grid rendering: builds the cell divs from the server state and updates
// their classes. Every piece of game knowledge (rules, combinations, flags)
// comes from the server; this file only decides how things are shown.

const Grid = (() => {
  let root = null;
  let cellEls = [];
  let builtKey = "";
  let onSelect = null;
  let flashTimer = 0;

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

  let lastGame = null;
  let currentCols = 1;

  function build(game) {
    const key = game.rows + "x" + game.cols;
    if (key === builtKey) return;
    builtKey = key;
    currentCols = game.cols;
    root.textContent = "";
    cellEls = [];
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
        div.className = "cell black";
      }
      root.appendChild(div);
      cellEls.push(div);
    }
  }

  // Sizes the cells so the whole grid fits the available space.
  function fit(game) {
    if (!game || cellEls.length === 0) return;
    const area = document.getElementById("grid-area");
    const topbar = document.getElementById("topbar");
    const pad = document.getElementById("numpad");
    const padVisible = pad !== null && pad.offsetParent !== null;
    const availW = Math.max(160, area.clientWidth - 16);
    const availH = Math.max(160, window.innerHeight - topbar.offsetHeight -
        (padVisible ? pad.offsetHeight + 16 : 0) - 48);
    const size = Math.max(22, Math.min(60, Math.floor(Math.min(
        availW / game.cols, availH / game.rows))));
    root.style.setProperty("--cell", size + "px");
  }

  function update(game, view) {
    lastGame = game;
    if (!game) {
      builtKey = "";
      cellEls = [];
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
    if (selIdx >= 0) {
      for (const run of game.runs) {
        if (run.cells.includes(selIdx)) {
          for (const ci of run.cells) highlighted.add(ci);
        }
      }
    }

    for (let idx = 0; idx < cellEls.length; ++idx) {
      const el = cellEls[idx];
      const c = game.cells[idx];
      if (c.kind !== "white") continue;
      el.querySelector(".digit").textContent =
          c.digit > 0 ? String(c.digit) : "";
      el.classList.toggle("filled", c.digit > 0);
      const noteEls = el.querySelectorAll(".note");
      for (let d = 1; d <= 9; ++d) {
        noteEls[d - 1].classList.toggle("on", (c.notes & (1 << (d - 1))) !== 0);
      }
      el.classList.toggle("flag", flagged.has(idx));
      el.classList.toggle("sel", idx === selIdx);
      el.classList.toggle("hl", highlighted.has(idx) && idx !== selIdx);
      el.classList.toggle("cursor", view.notesMode && idx === selIdx);
    }
    fit(game);
  }

  // Briefly outlines cells (used to mark wrong digits after Solve).
  function flashWrong(indices) {
    if (!indices || indices.length === 0) return;
    window.clearTimeout(flashTimer);
    for (const idx of indices) {
      if (cellEls[idx]) cellEls[idx].classList.add("wrong");
    }
    flashTimer = window.setTimeout(() => {
      for (const idx of indices) {
        if (cellEls[idx]) cellEls[idx].classList.remove("wrong");
      }
    }, 2500);
  }

  return { init, update, fit, flashWrong };
})();
