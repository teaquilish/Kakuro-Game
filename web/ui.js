"use strict";

// Panel, message area, timer, dialogs, theme and menus. The page never
// computes game rules; everything shown here comes from the server state.

const UI = (() => {
  const $ = (id) => document.getElementById(id);
  const MAX_MSGS = 3;  // the fixed area shows the latest few messages

  // --- theme ----------------------------------------------------------------

  function systemDark() {
    return window.matchMedia("(prefers-color-scheme: dark)").matches;
  }

  function applyTheme(choice) {
    // choice: "light" | "dark" | "system"
    document.documentElement.dataset.theme =
        choice === "light" || choice === "dark"
            ? choice
            : (systemDark() ? "dark" : "light");
  }

  function initTheme() {
    // ?theme=dark|light in the URL overrides for this page load only.
    let forced = "";
    try {
      forced = new URLSearchParams(location.search).get("theme") || "";
    } catch (e) { /* ignore */ }
    if (forced === "dark" || forced === "light") {
      document.documentElement.dataset.theme = forced;
    } else {
      applyTheme(getThemeChoice());
    }
    // Follow the system while the player has not chosen manually.
    window.matchMedia("(prefers-color-scheme: dark)").addEventListener("change", (e) => {
      if (!localStorage.getItem("kakuro-theme")) {
        document.documentElement.dataset.theme = e.matches ? "dark" : "light";
      }
    });
  }

  function getThemeChoice() {
    const saved = localStorage.getItem("kakuro-theme");
    return saved === "light" || saved === "dark" ? saved : "system";
  }

  function setThemeChoice(choice) {
    if (choice === "light" || choice === "dark") {
      localStorage.setItem("kakuro-theme", choice);
      applyTheme(choice);
    } else {
      localStorage.removeItem("kakuro-theme");
      applyTheme("system");
    }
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

  // --- the fixed message area ----------------------------------------------------

  function pushMessage(text, kind) {
    const box = $("message-area");
    const div = document.createElement("div");
    div.className = "msg " + (kind || "info");
    div.textContent = text;
    box.prepend(div);
    while (box.childElementCount > MAX_MSGS) box.lastElementChild.remove();
    box.scrollTop = 0;
    markLongMessage();
    return div;
  }

  function log(text, kind) {
    pushMessage(text, kind);
  }

  // Says when the latest message is longer than the band under the board.
  function markLongMessage() {
    const box = $("message-area");
    const long = box.scrollHeight > box.clientHeight + 1;
    $("message-more").hidden = !long;
    box.classList.toggle("more", long &&
        box.scrollTop + box.clientHeight < box.scrollHeight - 2);
  }

  function openMessage() {
    const latest = $("message-area").firstElementChild;
    if (!latest) return;
    $("message-full").textContent = latest.textContent;
    $("message-dialog").showModal();
  }

  function clearLog() {
    $("message-area").textContent = "";
    markLongMessage();
  }

  let statusTimer = 0;
  let statusEl = null;
  function setStatus(text) {
    window.clearTimeout(statusTimer);
    if (statusEl) { statusEl.remove(); statusEl = null; markLongMessage(); }
    if (!text) return;
    statusEl = pushMessage(text, "info");
    statusTimer = window.setTimeout(() => {
      if (statusEl) { statusEl.remove(); statusEl = null; markLongMessage(); }
    }, 6000);
  }

  // --- what you are playing (top bar) -----------------------------------------------

  function setPuzzleTitle(game) {
    const name = $("puzzle-name");
    const diff = $("puzzle-difficulty");
    if (!game || !game.puzzle) {
      name.textContent = "Kakuro";
      diff.textContent = "";
      return;
    }
    const id = game.puzzle.id || "";
    if (id.indexOf("generated/") === 0) {
      name.textContent = "New puzzle";
    } else if (id === "saved") {
      name.textContent = "Your game";
    } else if (id === "imported") {
      name.textContent = "Your puzzle";
    } else {
      name.textContent = id.split("/").pop().replace(/\.kakuro$/, "");
    }
    diff.textContent = game.puzzle.difficulty || "";
  }

  // --- offline banner -------------------------------------------------------------

  function setOffline(off) {
    $("offline-banner").hidden = !off;
  }

  // --- generation progress (lives inside the new-puzzle window) ---------------------

  function showGenProgress(text) {
    $("gen-text").textContent = text || "";
    $("gen-progress").hidden = false;
  }

  function setGenText(text) {
    $("gen-text").textContent = text || "";
  }

  function hideGenProgress() {
    $("gen-progress").hidden = true;
  }

  // --- win moment -------------------------------------------------------------------

  function showWin(game) {
    let score = "";
    const hints = game.hintsUsed || 0;
    const mistakes = game.mistakes || 0;
    if (hints > 0) score += " · " + hints + (hints === 1 ? " hint" : " hints");
    if (mistakes > 0) {
      score += " · " + mistakes + (mistakes === 1 ? " mistake" : " mistakes");
    }
    // The win message says when Lazy filled the last cells (item 6).
    if (game.winUsedLazy) score += " · Lazy filled the last cells";
    $("win-time").textContent =
        "Your time: " + fmtTime(game.winTimeMs) + score;
    const overlay = $("win-overlay");
    overlay.hidden = false;
    // The card animates in (CSS disables it for reduced motion).
    const card = $("win-card");
    card.style.animation = "none";
    void card.offsetWidth;
    card.style.animation = "";
    pushMessage("Puzzle solved in " + fmtTime(game.winTimeMs) + "." + score,
                "win");
    $("btn-win-new").focus();
  }

  function hideWin() {
    $("win-overlay").hidden = true;
  }

  // --- runs panel ------------------------------------------------------------------

  // The count line speaks to the player, not to a machine (D0008); the
  // cases are checked in this order.
  function comboCountText(alive, total) {
    if (alive === 0) return "No group fits anymore — undo or change a digit.";
    if (alive === 1) return "Only one group fits — that is your move.";
    if (alive === total) return "All " + total + " groups still fit.";
    return "Only " + alive + " groups still fit.";
  }

  // The purpose line: what the list is for, in plain words (D0008).
  // Runs cover 2-9 cells (board validation), so the plural is always right.
  function purposeText(run) {
    return "These " + run.cells.length + " cells must add up to " +
        run.sum + ". These groups still fit:";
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
      block.classList.add(run.horizontal ? "across" : "down");
      const sum = document.createElement("span");
      sum.className = "run-sum";
      sum.textContent = String(run.sum);
      h.append(sum, " " + (run.horizontal ? "across" : "down") +
          " · " + run.cells.length + " cells");
      block.appendChild(h);
      const purpose = document.createElement("p");
      purpose.className = "run-purpose";
      purpose.textContent = purposeText(run);
      block.appendChild(purpose);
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

  // --- button states ------------------------------------------------------------------

  function updateButtons(game, notesMode, selected) {
    const has = game !== null;
    $("btn-hint").disabled = !has;
    $("btn-check").disabled = !has;
    $("btn-solve").disabled = !has;
    $("btn-step").disabled = !has;
    $("btn-auto-notes").disabled = !has;
    $("btn-restart").disabled = !has;
    $("btn-undo").disabled = !has || !game.canUndo;
    $("btn-redo").disabled = !has || !game.canRedo;
    $("btn-notes").disabled = !has || !selected;
    $("btn-erase").disabled = !has || !selected;
    for (const b of document.querySelectorAll(".pad-digit")) b.disabled = !has || !selected;
    // Active modes are clearly visible.
    $("btn-notes").setAttribute("aria-pressed", notesMode ? "true" : "false");
    $("btn-notes").classList.toggle("active", notesMode);
    // Try mode: the pad says so, a quiet line explains it, and the
    // guesses' fate shows while any guess exists.
    const guesses = has && game.cells.some((c) => c.try === 1);
    $("numpad").classList.toggle("try", has && game.tryMode === true);
    $("try-note").hidden = !(has && game.tryMode === true);
    $("guess-row").hidden = !guesses;
    $("btn-keep").disabled = !guesses;
    $("btn-discard").disabled = !guesses;
  }

  function setCheckFollowups(showArea, showCells) {
    $("check-followups").hidden = !(showArea || showCells);
    $("btn-check-area").hidden = !showArea;
    $("btn-check-cells").hidden = !showCells;
  }

  // --- the new-puzzle window -------------------------------------------------------------

  function openNewPuzzle() {
    const dlg = $("new-puzzle-dialog");
    if (!dlg.open) dlg.showModal();
  }

  function closeNewPuzzle() {
    const dlg = $("new-puzzle-dialog");
    if (dlg.open) dlg.close();
  }

  // The bundled puzzles as a list, grouped by difficulty.
  function fillPuzzleList(puzzles) {
    const box = $("puzzle-list");
    box.textContent = "";
    if (puzzles.length === 0) {
      const p = document.createElement("p");
      p.className = "hint-text quiet";
      p.textContent = "No puzzles bundled.";
      box.appendChild(p);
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
      const g = document.createElement("div");
      g.className = "pl-group";
      const h = document.createElement("h4");
      h.textContent = difficulty;
      g.appendChild(h);
      const items = document.createElement("div");
      items.className = "pl-items";
      for (const p of list) {
        const b = document.createElement("button");
        b.type = "button";
        b.textContent = p.id.split("/").pop().replace(/\.kakuro$/, "");
        b.dataset.puzzleId = p.id;
        items.appendChild(b);
      }
      g.appendChild(items);
      box.appendChild(g);
    }
  }

  // --- the settings window ----------------------------------------------------

  function openSettings() {
    const dlg = $("settings-dialog");
    if (!dlg.open) dlg.showModal();
  }

  function closeSettings() {
    const dlg = $("settings-dialog");
    if (dlg.open) dlg.close();
  }

  // Reflects the current settings in the window's controls. Called on
  // every render, so a failed server call snaps the control back.
  function syncSettings(assist, tryOn) {
    // The server names the modes ("Lazy"); the radios hold the lowercase
    // values. Compare without case.
    const want = String(assist || "").toLowerCase();
    for (const r of document.querySelectorAll('input[name="set-assist"]')) {
      r.checked = r.value === want;
    }
    $("set-try-on").checked = !!tryOn;
    const theme = getThemeChoice();
    for (const r of document.querySelectorAll('input[name="set-theme"]')) {
      r.checked = r.value === theme;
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
    initTheme, getThemeChoice, setThemeChoice, fmtTime, updateTimer, log,
    clearLog, markLongMessage, openMessage, setStatus, setOffline, showGenProgress, setGenText,
    hideGenProgress, showWin, hideWin, updatePanel, updateButtons,
    setCheckFollowups, fillPuzzleList, setPuzzleTitle, openNewPuzzle,
    closeNewPuzzle, openSettings, closeSettings, syncSettings, confirmDialog,
  };
})();