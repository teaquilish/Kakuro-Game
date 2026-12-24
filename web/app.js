"use strict";

// The game page's brain: talks to the server, keeps the current state,
// handles keyboard and on-screen input, wires every control. All rules,
// combinations and explanations are computed by the C++ server.

(() => {
  const $ = (id) => document.getElementById(id);

  let game = null;        // latest server state (null: no puzzle loaded)
  let selected = null;    // {r, c} of the selected white cell
  let notesMode = false;
  let online = true;
  let winOverlayShown = false;
  let pageLoading = true;   // the state the page opened with: no win card
  let lastPuzzleId = null;  // restored from sessionStorage at startup
  let hintLevel = 1;        // one Hint button cycles 1 -> 2 -> 3 -> 1
  let assistMode = "classic"; // the assist setting, mirrored from the server
  let tryOn = false;          // Try mode, mirrored from the server state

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
  // Every action renders right away: the board never waits for the poll.
  async function act(path, body) {
    try {
      const { data } = await postJSON(path, body);
      setOnline(true);
      if (data.state !== undefined) applyState(data.state);
      render();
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

  function applyState(s) {
    game = s;
    if (!game) {
      selected = null;
      winOverlayShown = false;
      return;
    }
    // The two play settings ride along with every state (item 6).
    if (typeof game.assist === "string") assistMode = game.assist;
    if (typeof game.tryMode === "boolean") tryOn = game.tryMode;
    if (game.puzzle.id !== lastPuzzleId) {
      // A different puzzle: forget selection, win card and hint cycle.
      lastPuzzleId = game.puzzle.id;
      try {
        sessionStorage.setItem("kakuro-pid", lastPuzzleId);
        sessionStorage.removeItem("kakuro-sel");
      } catch (e) { /* private mode */ }
      selected = null;
      winOverlayShown = false;
      hintLevel = 1;
      updateHintTitle();
      UI.hideWin();
      markCurrentPuzzle(lastPuzzleId);
    }
    // Keep the selection on a white cell.
    if (selected) {
      const c = cellAt(selected.r, selected.c);
      if (!c || c.kind !== "white") selected = null;
    }
    if (!selected && !restoreSelection()) selectFirstWhite();
    // Win moment bookkeeping.
    if (game.won && !winOverlayShown) {
      winOverlayShown = true;
      // Reloading a page with a solved board is not a new win.
      if (!pageLoading) UI.showWin(game);
    } else if (!game.won && winOverlayShown) {
      winOverlayShown = false;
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

  function render(stagger) {
    $("empty-state").hidden = game !== null;
    document.body.classList.toggle("no-game", game === null);
    Grid.update(game, { selected, notesMode, stagger: stagger || [] });
    UI.updatePanel(game, selected);
    UI.updateTimer(game);
    UI.updateButtons(game, notesMode, selected);
    UI.setPuzzleTitle(game);
    UI.syncSettings(assistMode, tryOn);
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
    if (notesMode) {
      const data = await act("/api/notes", { row: r, col: c, digit: d });
      if (data && !data.ok) UI.setStatus(data.error || "That did not work.");
      return;
    }
    // Digit entry goes the long way round: the response carries the
    // move's cells (filledCells, typed cell first) so the page can
    // stagger a Lazy batch behind the typed digit.
    let data;
    try {
      const res = await postJSON("/api/digit", { row: r, col: c, digit: d });
      setOnline(true);
      data = res.data;
      if (data.state !== undefined) applyState(data.state);
      render(data.filledCells || []);
    } catch (e) {
      setOnline(false);
      UI.setStatus("The Kakuro program is not answering.");
      return;
    }
    if (!data.ok) {
      UI.setStatus(data.error || "That did not work.");
      return;
    }
    // Lazy brought extra cells with it: say so, and say Undo covers
    // them all, so the batch never feels like a mystery.
    const filled = data.filledCells || [];
    if (filled.length > 1) {
      const extra = filled.length - 1;
      UI.setStatus("Lazy filled " + extra +
          (extra === 1 ? " more cell" : " more cells") +
          " — one Undo brings them all back.");
    }
    // A fresh position: the hint cycle starts over.
    hintLevel = 1;
    updateHintTitle();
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

  // --- Try mode and the assist setting (item 6) -------------------------------

  async function doKeep() {
    const data = await act("/api/keep");
    if (data && data.ok) UI.log(data.message || "Guesses kept.", "info");
  }

  async function doDiscard() {
    const data = await act("/api/discard");
    if (data && data.ok) UI.log(data.message || "Guesses discarded.", "info");
  }

  async function setAssistMode(mode) {
    const data = await act("/api/assist", { mode });
    if (!data) return;
    if (!data.ok) {
      UI.setStatus(data.error || "Could not change the assist mode.");
      return;
    }
    UI.setStatus("Assist: " + (data.mode || mode) + ".");
  }

  async function setTryMode(on) {
    const data = await act("/api/try", { on });
    if (!data) return;
    if (!data.ok) {
      UI.setStatus(data.error || "Could not change Try mode.");
      return;
    }
    UI.setStatus(on ? "Try mode on: digits you type are guesses."
                    : "Try mode off.");
  }

  // --- the import window (item 7) -------------------------------------------

  function openImport() {
    closeMoreMenu();
    $("import-text").value = "";
    importNote("", false);
    $("btn-import-do").disabled = true;
    $("import-dialog").showModal();
  }

  function importNote(message, isErr) {
    const res = $("import-result");
    res.textContent = message;
    res.classList.toggle("err", !!isErr);
  }

  // First step: parse and count. Nothing is loaded yet.
  async function checkImport() {
    const text = $("import-text").value;
    $("btn-import-do").disabled = true;
    let data;
    try {
      const res = await postJSON("/api/import", { text });
      data = res.data;
      setOnline(true);
    } catch (e) {
      setOnline(false);
      UI.setStatus("The Kakuro program is not answering.");
      return;
    }
    if (!data.ok) {
      importNote(data.error || "That text could not be read.", true);
      return;
    }
    if (data.solutions === "none") {
      importNote("0 solutions — this puzzle cannot be solved, so it " +
                 "cannot be imported.", true);
      return;
    }
    if (data.solutions === "one") {
      importNote("1 solution — ready to import.");
    } else if (data.solutions === "multiple") {
      importNote("More than one solution fits — the puzzle is not " +
                 "unique. You can still import it.");
    } else {
      importNote("The check could not finish; the puzzle is large. " +
                 "You can still import it.");
    }
    $("btn-import-do").disabled = false;
  }

  // Second step: load the checked text as the current game.
  async function doImport() {
    const text = $("import-text").value;
    const data = await act("/api/import", { text, load: true });
    if (!data) return;
    if (!data.ok) {
      importNote(data.error || "That did not work.", true);
      return;
    }
    $("import-dialog").close();
    UI.log(data.message || "Puzzle imported.", "info");
    // A fresh position: the hint cycle starts over.
    hintLevel = 1;
    updateHintTitle();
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
        "Restart this puzzle? Digits, notes, guesses and the timer are " +
        "cleared.");
    if (!ok) return;
    const data = await act("/api/restart");
    if (data && data.ok) {
      UI.clearLog();
      UI.setCheckFollowups(false, false);
      hintLevel = 1;
      updateHintTitle();
      UI.setStatus("Puzzle restarted.");
    }
  }

  // Hint is one button: where to look, then why, then the digit itself.
  const HINT_TITLES = [
    "Hint (H): show where to look",
    "Hint (H): explain why",
    "Hint (H): fill the digit",
  ];

  function updateHintTitle() {
    $("btn-hint").title = HINT_TITLES[hintLevel - 1];
  }

  async function doHint() {
    if (!game) return;
    const data = await act("/api/hint", { level: hintLevel });
    if (!data) return;
    UI.log(data.message || data.error || "No hint.", data.ok ? "hint" : "error");
    if (data.ok && data.fillCell >= 0) {
      // Move the selection to the filled cell so the player sees it.
      selectCell(Math.floor(data.fillCell / game.cols), data.fillCell % game.cols);
      hintLevel = 1;  // the position changed; the cycle starts over
    } else {
      hintLevel = hintLevel % 3 + 1;
    }
    updateHintTitle();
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
    closeMoreMenu();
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
    closeMoreMenu();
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
      UI.log("Loaded " + id.split("/").pop().replace(/\.kakuro$/, "") + ".",
             "info");
      UI.setCheckFollowups(false, false);
    } else {
      UI.setStatus(data.error || "Could not load that puzzle.");
    }
  }

  // --- the new-puzzle window -----------------------------------------------------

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
      opt.textContent = n + "×" + n;
      sel.appendChild(opt);
    }
    sel.value = String(Math.min(Math.max(current, 4), max));
  }

  // Mark the bundled list entry of the puzzle being played.
  function markCurrentPuzzle(id) {
    for (const b of document.querySelectorAll("#puzzle-list button")) {
      if (b.dataset.puzzleId === id) b.setAttribute("aria-current", "true");
      else b.removeAttribute("aria-current");
    }
  }

  // --- generation (progress lives inside the window) ------------------------------

  let genJobId = null;   // id of the job we follow, null when none
  let genTimer = 0;

  function genText(job) {
    return "Generating a " + job.difficulty + " " + job.size + "×" +
        job.size + " puzzle… seeds tried: " + job.seedsTried +
        ", attempts: " + job.attempts;
  }

  // While a generation job runs, the Generate button wears the quiet
  // loading look (§6.7): "Generating…" + aria-busy, disabled appearance —
  // but it stays focusable, so the focus ring survives.
  function setGenerateBusy(busy) {
    const b = $("btn-generate");
    if (busy) {
      b.textContent = "Generating…";
      b.setAttribute("aria-busy", "true");
      b.classList.add("busy");
    } else {
      b.textContent = "Generate";
      b.removeAttribute("aria-busy");
      b.classList.remove("busy");
    }
  }

  function stopGenerate() {
    genJobId = null;
    window.clearInterval(genTimer);
    genTimer = 0;
    UI.hideGenProgress();
    setGenerateBusy(false);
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
      UI.log("Generated a new " + job.difficulty + " " + job.size + "×" +
             job.size + " puzzle.", "info");
      UI.setCheckFollowups(false, false);
      UI.closeNewPuzzle();
      await refresh();  // the new puzzle is the current game now
    } else if (job.phase === "failed") {
      stopGenerate();
      UI.setStatus(job.error || "Generation failed.");
    } else if (job.phase === "cancelled") {
      stopGenerate();
      UI.setStatus("Generation cancelled.");
    }
  }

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
    setGenerateBusy(true);
    UI.showGenProgress("Starting generation…");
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

  async function loadPuzzleList() {
    try {
      const { data } = await getJSON("/api/puzzles");
      setOnline(true);
      UI.fillPuzzleList(data.puzzles || []);
      if (lastPuzzleId) markCurrentPuzzle(lastPuzzleId);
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
    if (e.key === "Escape") {
      UI.hideWin();
      closeMoreMenu();
      return;
    }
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

  // --- the More menu ------------------------------------------------------------------

  function closeMoreMenu() {
    $("more-menu").hidden = true;
    $("btn-more").setAttribute("aria-expanded", "false");
  }

  function toggleMoreMenu() {
    const menu = $("more-menu");
    const show = menu.hidden;
    menu.hidden = !show;
    $("btn-more").setAttribute("aria-expanded", show ? "true" : "false");
  }

  // Clicking anywhere outside the menu closes it.
  document.addEventListener("click", (e) => {
    if (!$("more-menu").hidden &&
        !e.target.closest("#more-wrap")) {
      closeMoreMenu();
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
  refreshSizeOptions();
  updateHintTitle();

  wire("btn-settings", UI.openSettings);
  wire("btn-keep", doKeep);
  wire("btn-discard", doDiscard);
  // The settings window: theme applies at once; the two play settings
  // go to the server, which remembers them between games.
  $("settings-dialog").addEventListener("change", (e) => {
    const t = e.target;
    if (t.name === "set-theme") {
      UI.setThemeChoice(t.value);
      render();
    } else if (t.name === "set-assist") {
      setAssistMode(t.value);
    } else if (t.id === "set-try-on") {
      setTryMode(t.checked);
    }
  });
  wire("btn-new-puzzle", UI.openNewPuzzle);
  wire("btn-generate", startGenerate);
  wire("btn-gen-cancel", cancelGenerate);
  wire("btn-hint", doHint);
  wire("btn-check", () => doCheck(1));
  wire("btn-check-area", () => doCheck(2));
  wire("btn-check-cells", () => doCheck(3));
  wire("btn-more", toggleMoreMenu);
  wire("btn-solve", doSolve);
  wire("btn-step", doStep);
  wire("btn-auto-notes", () => doAutoNotes(false));
  wire("btn-restart", doRestart);
  wire("btn-import", openImport);
  wire("btn-import-check", checkImport);
  wire("btn-import-do", doImport);
  wire("btn-print", () => window.print());
  wire("message-more", UI.openMessage);
  $("message-area").addEventListener("scroll", UI.markLongMessage);
  window.addEventListener("resize", UI.markLongMessage);
  wire("btn-notes", toggleNotes);
  wire("btn-erase", clearCell);
  for (const b of document.querySelectorAll(".pad-digit")) {
    b.addEventListener("click", () => enterDigit(Number(b.dataset.digit)));
  }
  // Bundled puzzles: one click loads and closes the window.
  $("puzzle-list").addEventListener("click", (e) => {
    const b = e.target.closest("button[data-puzzle-id]");
    if (!b) return;
    UI.closeNewPuzzle();
    loadPuzzle(b.dataset.puzzleId);
  });
  // Combinations above the pad (phone): the toggle shows them.
  wire("btn-combos-toggle", () => {
    const info = $("runs-info");
    const show = info.classList.toggle("open");
    $("btn-combos-toggle").setAttribute("aria-expanded", show ? "true" : "false");
  });
  $("new-difficulty").addEventListener("change", refreshSizeOptions);
  // First visit: one click on a difficulty starts a game of that kind, in
  // the largest size it delivers. The window shows the progress.
  $("empty-state").addEventListener("click", (e) => {
    const b = e.target.closest("button[data-difficulty]");
    if (!b) return;
    $("new-difficulty").value = b.dataset.difficulty;
    refreshSizeOptions();
    $("gen-size").value = $("gen-size").lastElementChild.value;
    UI.openNewPuzzle();
    startGenerate();
  });
  wire("btn-empty-list", UI.openNewPuzzle);
  wire("btn-empty-import", openImport);
  wire("btn-win-new", () => { UI.hideWin(); UI.openNewPuzzle(); });
  $("win-overlay").addEventListener("click", (e) => {
    if (e.target.id === "win-overlay" || e.target.id === "btn-win-close") {
      UI.hideWin();
    }
  });

  // The server embeds the current state, the puzzle list, the feasible
  // sizes and a running job into the page (see index.html), so the first
  // paint already shows everything; polling keeps it fresh afterwards.
  let initial = null;
  try {
    const el = $("initial-state");
    if (el) initial = JSON.parse(el.textContent);
  } catch (e) {
    initial = null;
  }
  if (initial) {
    if (Array.isArray(initial.puzzles)) UI.fillPuzzleList(initial.puzzles);
    if (initial.feasibleMax) {
      for (const d of ["easy", "medium", "hard"]) {
        if (typeof initial.feasibleMax[d] === "number") {
          feasibleMax[d] = initial.feasibleMax[d];
        }
      }
      refreshSizeOptions();
    }
    if (initial.state) applyState(initial.state);
    pageLoading = false;
    // With no game yet, the embedded settings still show in the window.
    if (typeof initial.assist === "string") assistMode = initial.assist;
    if (typeof initial.tryMode === "boolean") tryOn = initial.tryMode;
    // A job may still run on the server after a page reload; the server
    // embeds it, so the progress shows on the first paint.
    if (initial.gen && initial.gen.phase === "running") {
      genJobId = initial.gen.jobId;
      setGenerateBusy(true);
      UI.showGenProgress(genText(initial.gen));
      genTimer = window.setInterval(pollGenerate, 700);
    }
  }
  if (lastPuzzleId) markCurrentPuzzle(lastPuzzleId);
  render();

  // ?new=1 opens the new-puzzle window on load (handy for screenshots
  // and for links that want to offer a fresh game). ?settings=1 opens
  // the settings window. ?reduce=1 skips animations, the same way
  // prefers-reduced-motion does — used when inspecting screenshots
  // headlessly, where animations do not run.
  try {
    const q = new URLSearchParams(location.search);
    if (q.has("new")) UI.openNewPuzzle();
    if (q.has("settings")) UI.openSettings();
    // ?import=1|err|ok opens the import window, pre-filled like a player
    // who just pressed "Check text" — used to inspect the three looks
    // headlessly, where the page cannot be typed into.
    if (q.has("import")) {
      openImport();
      const demo = q.get("import") || "";
      if (demo === "err") {
        $("import-text").value = "hello";
        importNote("line 1 column 1: unknown token \"hello\"", true);
      } else if (demo === "ok") {
        $("import-text").value = "# 4\\ 3\\\n\\3 . .\n\\4 . .\n";
        importNote("1 solution — ready to import.", false);
        $("btn-import-do").disabled = false;
      }
    }
    if (q.has("reduce")) document.documentElement.dataset.reduce = "1";
  } catch (e) { /* ignore */ }

  loadPuzzleList();
  refresh().then(() => { pageLoading = false; });
  window.setInterval(refresh, 1000);
})();