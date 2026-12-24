"use strict";

// The game page's brain: talks to the server, keeps the current state,
// handles keyboard and on-screen input, wires every button. All rules,
// combinations and explanations are computed by the C++ server.

(() => {
  const $ = (id) => document.getElementById(id);

  let game = null;        // latest server state (null: no puzzle loaded)
  let selected = null;    // {r, c} of the selected white cell
  let notesMode = false;
  let online = true;
  let winBannerShown = false;
  let lastPuzzleId = null;  // restored from sessionStorage at startup

  // --- server communication ---------------------------------------------------

  async function getJSON(path) {
    const res = await fetch(path, { headers: { Accept: "application/json" } });
    return { res, data: await res.json() };
  }

  async function postJSON(path, body) {
    const res = await fetch(path, {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify(body === undefined ? {} : body),
    });
    return { res, data: await res.json() };
  }

  function setOnline(now) {
    if (now === online) return;
    online = now;
    UI.setOffline(!online);
  }

  async function refresh() {
    try {
      const { data } = await getJSON("/api/state");
      setOnline(true);
      applyState(data.state);
    } catch (e) {
      setOnline(false);
    }
    render();
  }

  // Performs one action; returns the server data, or null when offline.
  async function act(path, body) {
    try {
      const { data } = await postJSON(path, body);
      setOnline(true);
      if (data.state !== undefined) applyState(data.state);
      return data;
    } catch (e) {
      setOnline(false);
      UI.setStatus("The Kakuro program is not answering.");
      return null;
    }
  }

  // --- state handling ----------------------------------------------------------

  function cellAt(r, c) {
    if (!game || r < 0 || r >= game.rows || c < 0 || c >= game.cols) return null;
    return game.cells[r * game.cols + c];
  }

  // Keep the dropdown on the puzzle that is actually loaded, so a page
  // reload mid-game does not show a different name than the board.
  // Puzzles that are not in the bundled list (generated, saved) get a
  // placeholder option instead of silently falling back to the first.
  function syncPuzzleMenu(id) {
    const select = $("puzzle-select");
    if (!id || select.options.length === 0) return;
    for (const opt of select.options) {
      if (opt.value === id) {
        select.value = id;
        return;
      }
    }
    let opt = select.querySelector("option[data-current]");
    if (!opt) {
      opt = document.createElement("option");
      opt.setAttribute("data-current", "");
      select.insertBefore(opt, select.firstChild);
    }
    opt.value = id;
    opt.textContent = "current puzzle";
    select.value = id;
  }

  function applyState(s) {
    game = s;
    if (!game) {
      selected = null;
      winBannerShown = false;
      return;
    }
    if (game.puzzle.id !== lastPuzzleId) {
      // A different puzzle: forget selection and win banner of the old one.
      lastPuzzleId = game.puzzle.id;
      try {
        sessionStorage.setItem("kakuro-pid", lastPuzzleId);
        sessionStorage.removeItem("kakuro-sel");
      } catch (e) { /* private mode */ }
      selected = null;
      winBannerShown = false;
      UI.hideWin();
      syncPuzzleMenu(lastPuzzleId);
    }
    // Keep the selection on a white cell.
    if (selected) {
      const c = cellAt(selected.r, selected.c);
      if (!c || c.kind !== "white") selected = null;
    }
    if (!selected && !restoreSelection()) selectFirstWhite();
    // Win banner bookkeeping.
    if (game.won && !winBannerShown) {
      winBannerShown = true;
      UI.showWin(game);
    } else if (!game.won && winBannerShown) {
      winBannerShown = false;
      UI.hideWin();
    }
  }

  function selectCell(r, c) {
    const cell = cellAt(r, c);
    if (!cell || cell.kind !== "white") return;
    selected = { r, c };
    try {
      sessionStorage.setItem("kakuro-sel", JSON.stringify(selected));
    } catch (e) { /* private mode: fine without it */ }
    render();
  }

  function selectFirstWhite() {
    if (!game) return;
    for (let idx = 0; idx < game.cells.length; ++idx) {
      if (game.cells[idx].kind === "white") {
        selectCell(Math.floor(idx / game.cols), idx % game.cols);
        return;
      }
    }
  }

  function restoreSelection() {
    try {
      const s = JSON.parse(sessionStorage.getItem("kakuro-sel") || "null");
      if (s && cellAt(s.r, s.c)?.kind === "white") {
        selected = { r: s.r, c: s.c };
        return true;
      }
    } catch (e) { /* ignore */ }
    return false;
  }

  function render() {
    Grid.update(game, { selected, notesMode });
    UI.updatePanel(game, selected);
    UI.updateTimer(game);
    UI.updateButtons(game, notesMode, selected);
  }

  // --- actions -------------------------------------------------------------------

  function requireSelection() {
    if (!selected) {
      UI.setStatus("Select a cell first (click it or use the arrow keys).");
      return false;
    }
    return true;
  }

  async function enterDigit(d) {
    if (!game || !requireSelection()) return;
    const { r, c } = selected;
    const data = notesMode
        ? await act("/api/notes", { row: r, col: c, digit: d })
        : await act("/api/digit", { row: r, col: c, digit: d });
    if (data && !data.ok) UI.setStatus(data.error || "That did not work.");
  }

  async function clearCell() {
    if (!game || !requireSelection()) return;
    const cell = cellAt(selected.r, selected.c);
    if (!cell) return;
    if (cell.digit > 0) {
      await act("/api/digit", { row: selected.r, col: selected.c, digit: 0 });
    } else if (cell.notes > 0) {
      await act("/api/notes",
                { row: selected.r, col: selected.c, clearNotes: true });
    }
  }

  function toggleNotes() {
    if (!game) return;
    notesMode = !notesMode;
    UI.setStatus(notesMode ? "Notes mode on (N again to turn it off)."
                           : "Notes mode off.");
    render();
  }

  async function doUndo() {
    const data = await act("/api/undo");
    if (data && !data.ok) UI.setStatus(data.error || "Nothing to undo.");
  }

  async function doRedo() {
    const data = await act("/api/redo");
    if (data && !data.ok) UI.setStatus(data.error || "Nothing to redo.");
  }

  async function doRestart() {
    const ok = await UI.confirmDialog(
        "Restart this puzzle? Digits, notes and the timer are cleared.");
    if (!ok) return;
    const data = await act("/api/restart");
    if (data && data.ok) {
      UI.clearLog();
      UI.setCheckFollowups(false, false);
      UI.setStatus("Puzzle restarted.");
    }
  }

  async function doHint() {
    if (!game) return;
    const level = Number($("hint-level").value);
    const data = await act("/api/hint", { level });
    if (!data) return;
    UI.log(data.message || data.error || "No hint.", data.ok ? "hint" : "error");
    if (data.ok && data.fillCell >= 0) {
      // Move the selection to the filled cell so the player sees it.
      selectCell(Math.floor(data.fillCell / game.cols), data.fillCell % game.cols);
    }
  }

  async function doCheck(level) {
    if (!game) return;
    const data = await act("/api/check", { level });
    if (!data) return;
    if (!data.ok) {
      UI.log(data.error || "The check failed.", "error");
      return;
    }
    UI.log(data.message, data.verdict === "deadEnd" ? "error" : "info");
    UI.setCheckFollowups(data.verdict === "deadEnd" && level < 2,
                         data.verdict === "deadEnd" && level < 3);
  }

  async function doSolve() {
    if (!game) return;
    const ok = await UI.confirmDialog(
        "Fill the grid with the solution? This does not count as a win, " +
        "and one Undo brings your digits back.");
    if (!ok) return;
    const data = await act("/api/solve", { mode: "fill" });
    if (!data) return;
    if (data.ok) {
      UI.log(data.message, "info");
      Grid.flashWrong(data.wrongCells || []);
      UI.setCheckFollowups(false, false);
    } else {
      UI.log(data.error || "Solve failed.", "error");
    }
  }

  async function doStep() {
    if (!game) return;
    const data = await act("/api/solve", { mode: "step" });
    if (!data) return;
    if (data.ok) {
      UI.log(data.explanation, "hint");
      selectCell(Math.floor(data.cell / game.cols), data.cell % game.cols);
    } else {
      UI.log(data.error || "Step failed.", "error");
    }
  }

  async function doAutoNotes(overwrite) {
    if (!game) return;
    const data = await act("/api/notes/auto", { overwrite });
    if (!data) return;
    if (!data.ok) {
      UI.log(data.error || "Auto notes failed.", "error");
      return;
    }
    if (data.wouldOverwrite) {
      const replace = await UI.confirmDialog(
          "Auto notes would replace your own pencil notes in " +
          data.overwriteCells.length + " cell(s). Replace them?");
      if (replace) await doAutoNotes(true);
      else UI.log("Kept your own notes.", "info");
      return;
    }
    UI.log("Pencil notes filled in " + data.filledCells.length + " cell(s).",
           "info");
  }

  async function loadPuzzle(id) {
    const data = await act("/api/load", { id });
    if (!data) return;
    if (data.ok) {
      UI.log("Loaded puzzle " + id + ".", "info");
      UI.setCheckFollowups(false, false);
    } else {
      UI.setStatus(data.error || "Could not load that puzzle.");
    }
  }

  async function newRandom(difficulty) {
    const data = await act("/api/new", { difficulty });
    if (!data) return;
    if (data.ok) {
      UI.log("Started a random " + difficulty + " puzzle.", "info");
      UI.setCheckFollowups(false, false);
    } else {
      UI.setStatus(data.error || "Could not start a new puzzle.");
    }
  }

  // --- generation -----------------------------------------------------------

  let genJobId = null;   // id of the job we follow, null when none
  let genTimer = 0;

  function genText(job) {
    return "Generating a " + job.difficulty + " " + job.size + "\u00d7" +
        job.size + " puzzle\u2026 seeds tried: " + job.seedsTried +
        ", attempts: " + job.attempts;
  }

  function stopGenerate() {
    genJobId = null;
    window.clearInterval(genTimer);
    genTimer = 0;
    UI.hideGenBar();
  }

  async function pollGenerate() {
    if (genJobId === null) return;
    let data;
    try {
      ({ data } = await getJSON("/api/generate/status"));
      setOnline(true);
    } catch (e) {
      setOnline(false);
      return;  // keep polling; the offline banner tells the story
    }
    const job = data.job;
    if (!job || job.jobId !== genJobId) return;
    UI.setGenText(genText(job));
    if (job.phase === "done") {
      stopGenerate();
      UI.log("Generated a new " + job.difficulty + " " + job.size + "\u00d7" +
             job.size + " puzzle.", "info");
      UI.setCheckFollowups(false, false);
      await refresh();  // the new puzzle is the current game now
    } else if (job.phase === "failed") {
      stopGenerate();
      UI.setStatus(job.error || "Generation failed.");
    } else if (job.phase === "cancelled") {
      stopGenerate();
      UI.setStatus("Generation cancelled.");
    }
  }

  // Size options per difficulty: the generator only delivers a target
  // difficulty up to a measured grid size (the server embeds the
  // maxima; PROGRESS.md item 4). Offer no size that cannot work.
  let feasibleMax = { easy: 6, medium: 7, hard: 9 };

  function refreshSizeOptions() {
    const sel = $("gen-size");
    const max = feasibleMax[$("new-difficulty").value] || 16;
    const current = Number(sel.value);
    sel.textContent = "";
    for (let n = 4; n <= max; ++n) {
      const opt = document.createElement("option");
      opt.value = String(n);
      opt.textContent = n + "\u00d7" + n;
      sel.appendChild(opt);
    }
    sel.value = String(Math.min(Math.max(current, 4), max));
  }

  $("new-difficulty").addEventListener("change", refreshSizeOptions);

  async function startGenerate() {
    if (genJobId !== null) {  // already following a job: just refresh it
      await pollGenerate();
      return;
    }
    const body = {
      size: Number($("gen-size").value),
      difficulty: $("new-difficulty").value,
    };
    let data;
    try {
      ({ data } = await postJSON("/api/generate", body));
      setOnline(true);
    } catch (e) {
      setOnline(false);
      UI.setStatus("The Kakuro program is not answering.");
      return;
    }
    if (!data.ok && data.jobId === undefined) {
      UI.setStatus(data.error || "Could not start generation.");
      return;
    }
    // !data.ok with a jobId: a job is already running (maybe from another
    // tab) — follow it instead of failing.
    genJobId = data.jobId;
    UI.showGenBar("Starting generation\u2026");
    window.clearInterval(genTimer);
    genTimer = window.setInterval(pollGenerate, 700);
    await pollGenerate();
  }

  async function cancelGenerate() {
    if (genJobId === null) return;
    try {
      await postJSON("/api/generate/cancel", { jobId: genJobId });
      // The next poll reports the cancelled phase and cleans up.
    } catch (e) {
      setOnline(false);
    }
  }

  async function loadPuzzleMenu() {
    try {
      const { data } = await getJSON("/api/puzzles");
      setOnline(true);
      UI.fillPuzzleMenu(data.puzzles || []);
      // Rebuilding the menu drops the selection; put it back on the
      // loaded puzzle.
      if (game && game.puzzle) syncPuzzleMenu(game.puzzle.id);
    } catch (e) {
      setOnline(false);
    }
  }

  // Nobody should be timed while the tab is hidden: tell the server.
  function sendPause() {
    postJSON("/api/pause", { paused: document.hidden }).catch(() => {});
  }
  document.addEventListener("visibilitychange", sendPause);
  if (document.hidden) sendPause();

  // --- keyboard --------------------------------------------------------------------

  function moveSelection(dr, dc) {
    if (!game) return;
    let r, c;
    if (selected) {
      r = selected.r;
      c = selected.c;
    } else {
      // Start at the opposite edge so the first press moves inward.
      r = dr > 0 ? 0 : game.rows - 1;
      c = dc > 0 ? 0 : game.cols - 1;
    }
    for (let step = 0; step < Math.max(game.rows, game.cols); ++step) {
      r += dr;
      c += dc;
      if (r < 0 || r >= game.rows || c < 0 || c >= game.cols) return;
      const cell = cellAt(r, c);
      if (cell && cell.kind === "white") {
        selectCell(r, c);
        return;
      }
    }
  }

  document.addEventListener("keydown", (e) => {
    if (e.ctrlKey || e.metaKey || e.altKey) {
      const k = e.key.toLowerCase();
      if (k === "z" && !e.shiftKey) { e.preventDefault(); doUndo(); }
      else if (k === "y" || (k === "z" && e.shiftKey)) { e.preventDefault(); doRedo(); }
      return;
    }
    const target = e.target;
    if (target instanceof HTMLElement &&
        (target.closest("dialog") ||
         ["SELECT", "INPUT", "TEXTAREA"].includes(target.tagName))) {
      return;  // let form controls keep their keys
    }
    if (e.key === "Escape") { UI.hideWin(); return; }
    if (e.key >= "1" && e.key <= "9") { e.preventDefault(); enterDigit(Number(e.key)); return; }
    switch (e.key) {
      case "ArrowUp": e.preventDefault(); moveSelection(-1, 0); break;
      case "ArrowDown": e.preventDefault(); moveSelection(1, 0); break;
      case "ArrowLeft": e.preventDefault(); moveSelection(0, -1); break;
      case "ArrowRight": e.preventDefault(); moveSelection(0, 1); break;
      case "Backspace":
      case "Delete": e.preventDefault(); clearCell(); break;
      case "n": case "N": e.preventDefault(); toggleNotes(); break;
      case "h": case "H": e.preventDefault(); doHint(); break;
      default: break;
    }
  });

  // --- wiring ------------------------------------------------------------------------

  function wire(id, fn) {
    $(id).addEventListener("click", fn);
  }

  try {
    lastPuzzleId = sessionStorage.getItem("kakuro-pid");
  } catch (e) { /* private mode */ }

  Grid.init(selectCell);
  UI.initTheme();

  wire("btn-theme", UI.toggleTheme);
  wire("btn-play", () => {
    const id = $("puzzle-select").value;
    if (!id) { UI.setStatus("Choose a puzzle first."); return; }
    loadPuzzle(id);
  });
  wire("btn-new", () => newRandom($("new-difficulty").value));
  wire("btn-generate", startGenerate);
  wire("btn-gen-cancel", cancelGenerate);
  wire("btn-hint", doHint);
  wire("btn-check", () => doCheck(1));
  wire("btn-check-area", () => doCheck(2));
  wire("btn-check-cells", () => doCheck(3));
  wire("btn-solve", doSolve);
  wire("btn-step", doStep);
  wire("btn-auto-notes", () => doAutoNotes(false));
  wire("btn-undo", doUndo);
  wire("btn-redo", doRedo);
  wire("btn-restart", doRestart);
  wire("btn-print", () => window.print());
  wire("pad-clear", clearCell);
  wire("pad-notes", toggleNotes);
  for (const b of document.querySelectorAll(".pad-digit")) {
    b.addEventListener("click", () => enterDigit(Number(b.dataset.digit)));
  }
  $("win-banner").addEventListener("click", UI.hideWin);

  // The server embeds the current state and puzzle list into the page
  // (see index.html), so the first paint already shows everything;
  // polling keeps it fresh afterwards.
  let initial = null;
  try {
    const el = $("initial-state");
    if (el) initial = JSON.parse(el.textContent);
  } catch (e) {
    initial = null;
  }
  if (initial) {
    if (Array.isArray(initial.puzzles)) UI.fillPuzzleMenu(initial.puzzles);
    if (initial.feasibleMax) {
      for (const d of ["easy", "medium", "hard"]) {
        if (typeof initial.feasibleMax[d] === "number") {
          feasibleMax[d] = initial.feasibleMax[d];
        }
      }
      refreshSizeOptions();
    }
    if (initial.state) applyState(initial.state);
    // A job may still run on the server after a page reload; the server
    // embeds it, so the progress bar shows on the first paint.
    if (initial.gen && initial.gen.phase === "running") {
      genJobId = initial.gen.jobId;
      UI.showGenBar(genText(initial.gen));
      genTimer = window.setInterval(pollGenerate, 700);
    }
  }
  render();

  loadPuzzleMenu();
  refresh();
  window.setInterval(refresh, 1000);
})();
