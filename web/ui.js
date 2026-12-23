"use strict";

// Panel, message log, timer, dialogs, theme and menu. The page never
// computes game rules; everything shown here comes from the server state.

const UI = (() => {
  const $ = (id) => document.getElementById(id);
  const MAX_LOG = 60;

  // --- theme ----------------------------------------------------------------

  function systemDark() {
    return window.matchMedia("(prefers-color-scheme: dark)").matches;
  }

  function initTheme() {
    // ?theme=dark|light in the URL overrides for this page load only.
    let forced = "";
    try {
      forced = new URLSearchParams(location.search).get("theme") || "";
    } catch (e) { /* ignore */ }
    const saved = localStorage.getItem("kakuro-theme");
    document.documentElement.dataset.theme =
        forced === "dark" || forced === "light"
            ? forced
            : saved === "dark" || saved === "light"
                ? saved
                : (systemDark() ? "dark" : "light");
    // Follow the system while the player has not chosen manually.
    window.matchMedia("(prefers-color-scheme: dark)").addEventListener("change", (e) => {
      if (!localStorage.getItem("kakuro-theme")) {
        document.documentElement.dataset.theme = e.matches ? "dark" : "light";
      }
    });
  }

  function toggleTheme() {
    const next = document.documentElement.dataset.theme === "dark" ? "light" : "dark";
    document.documentElement.dataset.theme = next;
    localStorage.setItem("kakuro-theme", next);
  }

  // --- timer ------------------------------------------------------------------

  function fmtTime(ms) {
    const total = Math.max(0, Math.floor(ms / 1000));
    const h = Math.floor(total / 3600);
    const m = Math.floor((total % 3600) / 60);
    const s = total % 60;
    const mm = h > 0 ? String(m).padStart(2, "0") : String(m);
    return (h > 0 ? h + ":" : "") + mm + ":" + String(s).padStart(2, "0");
  }

  function updateTimer(game) {
    $("timer").textContent = game ? fmtTime(game.timerMs) : "0:00";
  }

  // --- message log and status ---------------------------------------------------

  function log(text, kind) {
    const box = $("log");
    const div = document.createElement("div");
    div.className = "log-item " + (kind || "info");
    div.textContent = text;
    box.prepend(div);
    while (box.childElementCount > MAX_LOG) box.lastElementChild.remove();
  }

  function clearLog() {
    $("log").textContent = "";
  }

  let statusTimer = 0;
  function setStatus(text) {
    const el = $("status");
    el.textContent = text || "";
    window.clearTimeout(statusTimer);
    if (text) {
      statusTimer = window.setTimeout(() => { el.textContent = ""; }, 6000);
    }
  }

  // --- offline banner -------------------------------------------------------------

  function setOffline(off) {
    $("offline-banner").hidden = !off;
  }

  // --- generation bar ---------------------------------------------------------------

  function showGenBar(text) {
    $("gen-text").textContent = text || "";
    $("gen-bar").hidden = false;
  }

  function setGenText(text) {
    $("gen-text").textContent = text || "";
  }

  function hideGenBar() {
    $("gen-bar").hidden = true;
  }

  // --- win banner -----------------------------------------------------------------

  function showWin(game) {
    const banner = $("win-banner");
    let score = "";
    const hints = game.hintsUsed || 0;
    const mistakes = game.mistakes || 0;
    if (hints > 0) score += " · " + hints + (hints === 1 ? " hint" : " hints");
    if (mistakes > 0) {
      score += " · " + mistakes + (mistakes === 1 ? " mistake" : " mistakes");
    }
    banner.textContent = "Solved! Your time: " + fmtTime(game.winTimeMs) +
        score + "  (close with Esc)";
    banner.hidden = false;
    log("Puzzle solved in " + fmtTime(game.winTimeMs) + "." + score, "win");
  }

  function hideWin() {
    $("win-banner").hidden = true;
  }

  // --- runs panel ------------------------------------------------------------------

  function comboCountText(alive, total) {
    if (alive === 0) return "No combination fits anymore.";
    if (total === 1) return "1 combination still fits.";
    return alive + " of " + total + " combinations still fit.";
  }

  function runsAt(game, idx) {
    const found = game.runs.filter((run) => run.cells.includes(idx));
    // Across runs first, then down, for a stable order.
    found.sort((a, b) => (b.horizontal ? 1 : 0) - (a.horizontal ? 1 : 0));
    return found;
  }

  function updatePanel(game, selected) {
    const box = $("runs-info");
    box.textContent = "";
    if (!game || !selected) {
      const p = document.createElement("p");
      p.className = "hint-text";
      p.textContent = "Select a cell to see its runs and the digit combinations that still fit.";
      box.appendChild(p);
      return;
    }
    const idx = selected.r * game.cols + selected.c;
    const runs = runsAt(game, idx);
    if (runs.length === 0) return;
    for (const run of runs) {
      const block = document.createElement("div");
      block.className = "run-block";
      const h = document.createElement("h2");
      h.textContent = run.sum + " " + (run.horizontal ? "across" : "down") +
          " · " + run.cells.length + " cells";
      block.appendChild(h);
      if (run.reason) {
        // The rules engine's plain-language explanation of the red flag.
        const why = document.createElement("p");
        why.className = "run-reason";
        why.textContent = run.reason;
        block.appendChild(why);
      }

      const fitsSet = new Set((run.fits || []).map((f) => f.join(",")));
      const list = document.createElement("ul");
      list.className = "combos";
      let alive = 0;
      for (const combo of run.combos || []) {
        const li = document.createElement("li");
        li.className = "combo";
        li.textContent = combo.join("+");
        const key = combo.join(",");
        if (fitsSet.has(key)) {
          alive += 1;
        } else {
          li.classList.add("dead");
        }
        list.appendChild(li);
      }
      block.appendChild(list);
      const count = document.createElement("p");
      count.className = "combo-count";
      count.textContent = comboCountText(alive, (run.combos || []).length);
      block.appendChild(count);
      box.appendChild(block);
    }
  }

  // --- buttons and notes mode --------------------------------------------------------

  function updateButtons(game, notesMode, selected) {
    const has = game !== null;
    $("btn-hint").disabled = !has;
    $("hint-level").disabled = !has;
    $("btn-check").disabled = !has;
    $("btn-solve").disabled = !has;
    $("btn-step").disabled = !has;
    $("btn-auto-notes").disabled = !has;
    $("btn-restart").disabled = !has;
    $("btn-undo").disabled = !has || !game.canUndo;
    $("btn-redo").disabled = !has || !game.canRedo;
    $("pad-clear").disabled = !has || !selected;
    $("pad-notes").disabled = !has || !selected;
    for (const b of document.querySelectorAll(".pad-digit")) b.disabled = !has || !selected;
    $("pad-notes").setAttribute("aria-pressed", notesMode ? "true" : "false");
    $("pad-notes").classList.toggle("active", notesMode);
  }

  function setCheckFollowups(showArea, showCells) {
    $("btn-check-area").hidden = !showArea;
    $("btn-check-cells").hidden = !showCells;
  }

  // --- puzzle menu -------------------------------------------------------------------

  function fillPuzzleMenu(puzzles) {
    const select = $("puzzle-select");
    select.textContent = "";
    if (puzzles.length === 0) {
      const opt = document.createElement("option");
      opt.value = "";
      opt.textContent = "no puzzles bundled";
      select.appendChild(opt);
      return;
    }
    const groups = new Map();
    for (const p of puzzles) {
      if (!groups.has(p.difficulty)) groups.set(p.difficulty, []);
      groups.get(p.difficulty).push(p);
    }
    for (const difficulty of ["easy", "medium", "hard"]) {
      const list = groups.get(difficulty);
      if (!list) continue;
      const og = document.createElement("optgroup");
      og.label = difficulty;
      for (const p of list) {
        const opt = document.createElement("option");
        opt.value = p.id;
        // Show just the file name, the group already says the difficulty.
        opt.textContent = p.id.split("/").pop().replace(/\.kakuro$/, "");
        og.appendChild(opt);
      }
      select.appendChild(og);
    }
  }

  // --- confirm dialog -------------------------------------------------------------------

  function confirmDialog(text) {
    return new Promise((resolve) => {
      const dlg = $("confirm-dialog");
      $("confirm-text").textContent = text;
      dlg.returnValue = "cancel";
      dlg.addEventListener("close", () => resolve(dlg.returnValue === "yes"),
                          { once: true });
      dlg.showModal();
    });
  }

  return {
    initTheme, toggleTheme, fmtTime, updateTimer, log, clearLog, setStatus,
    setOffline, showGenBar, setGenText, hideGenBar, showWin, hideWin,
    updatePanel, updateButtons, setCheckFollowups, fillPuzzleMenu,
    confirmDialog,
  };
})();
