// Interactive browser UI for inspecting Wasm modules, manifests and saved JSON reports.
// All guest names and findings are rendered exclusively through DOM textContent.

const root = document.getElementById("inspector-app");
if (root) {
  const base = root.dataset.base || "";
  const samplesEl = document.getElementById("inspector-samples");
  const SAMPLES = samplesEl ? JSON.parse(samplesEl.textContent || "{}") : {};

  let worker = null;
  let nextReqId = 1;
  const pending = new Map();

  function ensureWorker() {
    if (worker) return worker;
    worker = new Worker(`${base}/inspector-worker.js`);
    worker.addEventListener("message", (event) => {
      const { id, ...rest } = event.data || {};
      const handler = pending.get(id);
      if (!handler) return;
      pending.delete(id);
      if (rest.ok) handler.resolve(rest);
      else handler.reject(new Error(rest.error || "Inspection failed."));
    });
    worker.addEventListener("error", (err) => {
      for (const [, h] of pending) h.reject(new Error(err.message || "Worker error."));
      pending.clear();
    });
    return worker;
  }

  function resetWorker() {
    if (worker) {
      worker.terminate();
      worker = null;
    }
    for (const [, h] of pending) h.reject(new Error("Cancelled."));
    pending.clear();
  }

  function callWorker(type, payload) {
    const id = nextReqId++;
    const w = ensureWorker();
    return new Promise((resolve, reject) => {
      pending.set(id, { resolve, reject });
      w.postMessage({ id, type, payload });
    });
  }

  const state = {
    report: null,
    origin: "sample", // "sample" | "browser" | "imported"
    label: "ticket.wat",
    sampleKey: "ticket",
    rawModules: null, // [{ name, bytes }] when scanned locally in browser
    warnings: [],
    error: "",
    requestedMode: "auto",
    wasi: false,
    blocks: [],
    moduleIdx: 0,
    selected: null, // { kind: "import" | "export", index: number }
    search: "",
    history: [],
  };

  // DOM refs
  const el = {
    sampleButtons: Array.from(root.querySelectorAll("[data-sample]")),
    fileInput: root.querySelector("#insp-files"),
    dropZone: root.querySelector("#insp-drop"),
    clearBtn: root.querySelector("#insp-clear"),
    dlHtmlBtn: root.querySelector("#insp-dl-html"),
    dlJsonBtn: root.querySelector("#insp-dl-json"),
    errorBox: root.querySelector("#insp-error"),
    warnBox: root.querySelector("#insp-warnings"),
    statusBadge: root.querySelector("#insp-status"),
    originBadge: root.querySelector("#insp-origin"),
    summaryTitle: root.querySelector("#insp-title"),
    summaryCounts: root.querySelector("#insp-counts"),
    cliCommand: root.querySelector("#insp-cli-cmd"),
    copyCliBtn: root.querySelector("#insp-copy-cli"),
    modeSelect: root.querySelector("#insp-mode"),
    wasiToggle: root.querySelector("#insp-wasi"),
    blockInput: root.querySelector("#insp-block-input"),
    blockAddBtn: root.querySelector("#insp-block-add"),
    blockChips: root.querySelector("#insp-blocks"),
    controlsBox: root.querySelector("#insp-controls"),
    readonlyNote: root.querySelector("#insp-readonly"),
    findingsSection: root.querySelector("#insp-findings"),
    findingsList: root.querySelector("#insp-findings-list"),
    searchInput: root.querySelector("#insp-search"),
    modulesList: root.querySelector("#insp-modules"),
    itemsList: root.querySelector("#insp-items"),
    itemsHeading: root.querySelector("#insp-items-heading"),
    detailsBox: root.querySelector("#insp-details"),
    backBtn: root.querySelector("#insp-back"),
  };

  function elNode(tag, className, text) {
    const node = document.createElement(tag);
    if (className) node.className = className;
    if (text !== undefined) node.textContent = text;
    return node;
  }

  function sigText(imp) {
    return `(${imp.params.join(", ")}) -> (${imp.results.join(", ")})`;
  }

  function providerOf(report, imp) {
    if (imp.module === "extism:host/env") return { kind: "kernel", label: "Extism kernel (extism:host/env)" };
    if (imp.module === "extism:host/user") return { kind: "host", label: "Host function (extism:host/user)" };
    if (imp.module === "wasi_snapshot_preview1") return { kind: "wasi", label: "WASI Preview 1 (wasi_snapshot_preview1)" };
    const idx = report.modules.findIndex((m) => m.name === imp.module && m.name !== "main");
    if (idx >= 0) return { kind: "module", index: idx, name: report.modules[idx].name, label: `Linked module "${report.modules[idx].name}"` };
    return { kind: "external", label: `External namespace "${imp.module}"` };
  }

  function consumersOf(report, modName, expName) {
    const out = [];
    report.modules.forEach((m, mi) => {
      m.imports.forEach((imp, ii) => {
        if (imp.module === modName && imp.name === expName) out.push({ mi, ii, moduleName: m.name });
      });
    });
    return out;
  }

  function isBlockCandidate(imp) {
    return imp.module === "extism:host/user"
      && imp.params.length === 1 && imp.params[0] === "i64"
      && imp.results.length === 1 && imp.results[0] === "i64";
  }

  function findingsForImport(report, source, mod, name) {
    return report.findings.filter((f) => f.source === source && f.module === mod && f.name === name);
  }

  function selectInitialItem() {
    const r = state.report;
    if (!r || !r.modules.length) {
      state.moduleIdx = 0;
      state.selected = null;
      return;
    }
    if (r.findings.length) {
      const f = r.findings[0];
      const mi = r.modules.findIndex((m) => m.name === f.source);
      if (mi >= 0) {
        const ii = r.modules[mi].imports.findIndex((imp) => imp.module === f.module && imp.name === f.name);
        state.moduleIdx = mi;
        state.selected = ii >= 0 ? { kind: "import", index: ii } : null;
        return;
      }
    }
    state.moduleIdx = r.modules.length - 1;
    const m = r.modules[state.moduleIdx];
    if (m.imports.length) state.selected = { kind: "import", index: 0 };
    else if (m.exports.length) state.selected = { kind: "export", index: 0 };
    else state.selected = null;
  }

  function loadSample(key) {
    const sample = SAMPLES[key];
    if (!sample) return;
    state.error = "";
    state.warnings = [];
    state.rawModules = null;
    state.origin = "sample";
    state.sampleKey = key;
    state.label = sample.label;
    state.report = structuredClone(sample.report);
    state.requestedMode = sample.report.mode === "wasm" ? "wasm" : "auto";
    state.wasi = Boolean(sample.report.wasi);
    state.blocks = [...sample.report.blocks];
    state.search = "";
    state.history = [];
    el.searchInput.value = "";
    selectInitialItem();
    render();
  }

  function recomputeSample(key) {
    if (key === "ticket" || key === "ticket-stamped") {
      const baseReport = structuredClone(SAMPLES.ticket.report);
      const hasStamp = state.blocks.includes("stamp");
      const mode = state.requestedMode === "wasm" ? "wasm" : "extism";
      baseReport.mode = mode;
      baseReport.wasi = mode === "wasm" ? false : state.wasi;
      baseReport.blocks = mode === "wasm" ? [] : [...state.blocks];
      baseReport.findings = mode === "extism" && !hasStamp
        ? structuredClone(SAMPLES.ticket.report.findings)
        : [];
      state.report = baseReport;
      state.sampleKey = hasStamp && mode === "extism" ? "ticket-stamped" : "ticket";
      render();
    } else if (SAMPLES[key]) {
      const copy = structuredClone(SAMPLES[key].report);
      if (state.requestedMode !== "auto") copy.mode = state.requestedMode;
      if (copy.mode === "wasm") {
        copy.wasi = false;
        copy.blocks = [];
        copy.findings = [];
      } else {
        copy.wasi = state.wasi;
        copy.blocks = [...state.blocks];
      }
      state.report = copy;
      render();
    }
  }

  async function recheckHostDeclarations() {
    if (state.origin === "imported") return;
    if (state.origin === "sample") {
      recomputeSample(state.sampleKey);
      return;
    }
    if (!state.rawModules) return;
    try {
      state.error = "";
      const res = await callWorker("scan-wasm", {
        entries: state.rawModules,
        mode: state.requestedMode,
        wasi: state.wasi,
        blocks: state.blocks,
      });
      state.report = res.report;
      render();
    } catch (err) {
      state.error = err.message;
      render();
    }
  }

  function buildCliCommand() {
    const r = state.report;
    if (!r) return "";
    if (state.origin === "imported") {
      return `extism-blood inspect --from-report ${state.label} --html report.html`;
    }
    const parts = ["extism-blood", "inspect", state.label];
    for (const m of r.modules) {
      if (m.name !== "main") parts.push("--module", m.name, `${m.name}.wasm`);
    }
    if (state.requestedMode !== "auto") parts.push("--mode", state.requestedMode);
    if (state.wasi && state.requestedMode !== "wasm") parts.push("--wasi");
    if (state.requestedMode !== "wasm") {
      for (const b of state.blocks) parts.push("--block", b);
    }
    return parts.join(" ");
  }

  async function handleFiles(fileList) {
    const files = Array.from(fileList || []);
    if (!files.length) return;
    state.error = "";
    state.warnings = [];

    const watFiles = files.filter((f) => f.name.toLowerCase().endsWith(".wat"));
    if (watFiles.length) {
      state.error = `WebAssembly text files (${watFiles[0].name}) require Wasmtime on the command line. Run: extism-blood inspect ${watFiles[0].name} --json > report.json, then open report.json here.`;
      render();
      return;
    }

    const jsonFiles = files.filter((f) => f.name.toLowerCase().endsWith(".json"));
    const wasmFiles = files.filter((f) => !f.name.toLowerCase().endsWith(".json"));

    try {
      if (jsonFiles.length === 1) {
        const text = await jsonFiles[0].text();
        const auxFiles = await Promise.all(
          wasmFiles.map(async (f) => ({ name: f.name, bytes: new Uint8Array(await f.arrayBuffer()) }))
        );
        const res = await callWorker("parse-json", {
          text,
          auxFiles,
          mode: state.requestedMode,
          wasi: state.wasi,
          blocks: state.blocks,
        });
        state.report = res.report;
        state.origin = res.origin;
        state.sampleKey = "";
        state.label = jsonFiles[0].name;
        state.warnings = res.warnings || [];
        state.rawModules = res.resolvedModules || null;
        state.wasi = Boolean(res.report.wasi);
        state.blocks = [...res.report.blocks];
        state.requestedMode = res.report.mode === "wasm" && res.origin === "imported" ? "wasm" : "auto";
        state.history = [];
        state.search = "";
        el.searchInput.value = "";
        selectInitialItem();
        render();
        return;
      }

      if (jsonFiles.length > 1) {
        throw new Error("Select one JSON report or manifest at a time.");
      }

      // One or more .wasm binaries: last file is "main", earlier files use stem as module name.
      const entries = [];
      const seenNames = new Set();
      for (let i = 0; i < wasmFiles.length; i++) {
        const f = wasmFiles[i];
        const bytes = new Uint8Array(await f.arrayBuffer());
        const isLast = i === wasmFiles.length - 1;
        const stem = f.name.replace(/\.wasm$/i, "") || `module_${i}`;
        const modName = isLast ? "main" : stem;
        if (seenNames.has(modName)) {
          throw new Error(`Duplicate module name "${modName}". Rename files before opening together.`);
        }
        seenNames.add(modName);
        entries.push({ name: modName, bytes });
      }
      const res = await callWorker("scan-wasm", {
        entries,
        mode: state.requestedMode,
        wasi: state.wasi,
        blocks: state.blocks,
      });
      state.report = res.report;
      state.origin = "browser";
      state.sampleKey = "";
      state.label = wasmFiles[wasmFiles.length - 1].name;
      state.rawModules = entries;
      state.warnings = [];
      state.history = [];
      state.search = "";
      el.searchInput.value = "";
      selectInitialItem();
      render();
    } catch (err) {
      state.error = err instanceof Error ? err.message : String(err);
      render();
    }
  }

  function downloadFile(filename, content, mimeType) {
    const blob = new Blob([content], { type: mimeType });
    const url = URL.createObjectURL(blob);
    const a = document.createElement("a");
    a.href = url;
    a.download = filename;
    document.body.append(a);
    a.click();
    a.remove();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
  }

  function render() {
    // Highlight active sample button
    for (const btn of el.sampleButtons) {
      const active = state.origin === "sample" && btn.dataset.sample === state.sampleKey;
      btn.setAttribute("aria-pressed", String(active));
    }

    // Error & warnings
    el.errorBox.hidden = !state.error;
    el.errorBox.textContent = state.error;

    el.warnBox.innerHTML = "";
    el.warnBox.hidden = !state.warnings.length;
    for (const w of state.warnings) {
      el.warnBox.append(elNode("p", "", w));
    }

    const r = state.report;
    if (!r) return;

    // Summary header
    el.summaryTitle.textContent = state.label;
    const totalImports = r.modules.reduce((acc, m) => acc + m.imports.length, 0);
    const totalExports = r.modules.reduce((acc, m) => acc + m.exports.length, 0);
    el.summaryCounts.textContent = `${r.modules.length} ${r.modules.length === 1 ? "module" : "modules"} · ${totalImports} ${totalImports === 1 ? "import" : "imports"} · ${totalExports} ${totalExports === 1 ? "export" : "exports"} · ${r.findings.length} ${r.findings.length === 1 ? "issue" : "issues"}`;

    el.statusBadge.className = "insp-badge";
    if (r.mode === "wasm") {
      el.statusBadge.textContent = "Wasm inventory";
      el.statusBadge.classList.add("insp-badge-neutral");
    } else if (r.findings.length) {
      el.statusBadge.textContent = "Unresolved imports";
      el.statusBadge.classList.add("insp-badge-issue");
    } else {
      el.statusBadge.textContent = "All imports matched";
      el.statusBadge.classList.add("insp-badge-ok");
    }

    if (state.origin === "imported") {
      el.originBadge.textContent = "Imported JSON · Checks were not repeated";
    } else if (state.origin === "browser") {
      el.originBadge.textContent = "Browser metadata scan · Guest did not run";
    } else {
      el.originBadge.textContent = "Built-in sample · Guest did not run";
    }

    el.cliCommand.textContent = buildCliCommand();

    // Host declaration controls
    const readonly = state.origin === "imported";
    el.readonlyNote.hidden = !readonly;
    el.modeSelect.disabled = readonly;
    el.modeSelect.value = state.requestedMode;
    el.wasiToggle.disabled = readonly || state.requestedMode === "wasm";
    el.wasiToggle.checked = state.wasi;
    el.blockInput.disabled = readonly || state.requestedMode === "wasm";
    el.blockAddBtn.disabled = readonly || state.requestedMode === "wasm";

    el.blockChips.innerHTML = "";
    for (const block of state.blocks) {
      const chip = elNode("span", "insp-chip");
      chip.append(elNode("code", "", block));
      if (!readonly && state.requestedMode !== "wasm") {
        const rm = elNode("button", "insp-chip-rm", "×");
        rm.type = "button";
        rm.setAttribute("aria-label", `Remove block declaration ${block}`);
        rm.addEventListener("click", () => {
          state.blocks = state.blocks.filter((b) => b !== block);
          recheckHostDeclarations();
        });
        chip.append(rm);
      }
      el.blockChips.append(chip);
    }

    // Findings list (compact single-row bars)
    el.findingsSection.hidden = !r.findings.length;
    el.findingsList.innerHTML = "";
    for (const f of r.findings) {
      const row = elNode("div", "insp-finding-row");
      const text = elNode("div", "insp-finding-text");
      text.append(elNode("span", "insp-badge insp-badge-issue", f.code));
      text.append(elNode("code", "", f.source));
      text.append(" needs ");
      text.append(elNode("code", "", `${f.module} → ${f.name}`));
      row.append(text);
      const jumpBtn = elNode("button", "insp-link-btn", "Inspect");
      jumpBtn.type = "button";
      jumpBtn.addEventListener("click", () => {
        const mi = r.modules.findIndex((m) => m.name === f.source);
        if (mi < 0) return;
        const ii = r.modules[mi].imports.findIndex((imp) => imp.module === f.module && imp.name === f.name);
        state.history.push({ moduleIdx: state.moduleIdx, selected: state.selected });
        state.moduleIdx = mi;
        state.selected = ii >= 0 ? { kind: "import", index: ii } : null;
        state.search = "";
        el.searchInput.value = "";
        render();
      });
      row.append(jumpBtn);
      el.findingsList.append(row);
    }

    // Modules pane
    el.modulesList.innerHTML = "";
    r.modules.forEach((m, i) => {
      const issueCount = r.findings.filter((f) => f.source === m.name).length;
      const btn = elNode("button", "insp-row-btn");
      btn.type = "button";
      btn.setAttribute("aria-current", i === state.moduleIdx ? "true" : "false");
      if (i === state.moduleIdx) btn.classList.add("is-selected");
      const left = elNode("span", "insp-row-name");
      left.append(elNode("code", "", m.name));
      if (m.name === "main") left.append(elNode("span", "insp-tag", "main"));
      btn.append(left);
      const right = elNode("span", "insp-row-meta");
      if (issueCount > 0) {
        right.append(elNode("span", "insp-badge insp-badge-issue", `${issueCount}`));
      } else {
        right.textContent = `${m.bytes} B`;
      }
      btn.append(right);
      btn.addEventListener("click", () => {
        state.moduleIdx = i;
        const mod = r.modules[i];
        state.selected = mod.imports.length ? { kind: "import", index: 0 } : mod.exports.length ? { kind: "export", index: 0 } : null;
        render();
      });
      el.modulesList.append(btn);
    });

    // Items pane (imports + exports of selected module)
    const mod = r.modules[state.moduleIdx];
    el.itemsHeading.textContent = mod ? `Imports & Exports · ${mod.name}` : "Imports & Exports";
    el.itemsList.innerHTML = "";
    if (mod) {
      const q = state.search.trim().toLowerCase();
      const matchedImports = mod.imports
        .map((imp, idx) => ({ imp, idx }))
        .filter(({ imp }) => !q || imp.name.toLowerCase().includes(q) || imp.module.toLowerCase().includes(q) || sigText(imp).toLowerCase().includes(q));
      const matchedExports = mod.exports
        .map((exp, idx) => ({ exp, idx }))
        .filter(({ exp }) => !q || exp.name.toLowerCase().includes(q));

      if (!matchedImports.length && !matchedExports.length) {
        el.itemsList.append(elNode("p", "insp-quiet insp-empty", "No matching imports or exports."));
      }
      if (matchedImports.length) {
        el.itemsList.append(elNode("h4", "insp-subhead", `Imports (${matchedImports.length})`));
        for (const { imp, idx } of matchedImports) {
          const issues = findingsForImport(r, mod.name, imp.module, imp.name);
          const isSel = state.selected && state.selected.kind === "import" && state.selected.index === idx;
          const btn = elNode("button", `insp-row-btn${isSel ? " is-selected" : ""}`);
          btn.type = "button";
          const mainLine = elNode("span", "insp-row-name");
          const mark = elNode(
            "span",
            issues.length ? "insp-dot insp-dot-issue" : r.mode === "wasm" ? "insp-dot insp-dot-neutral" : "insp-dot insp-dot-ok",
            issues.length ? "!" : r.mode === "wasm" ? "·" : "✓"
          );
          mainLine.append(mark);
          mainLine.append(elNode("code", "", imp.name));
          btn.append(mainLine);
          btn.append(elNode("span", "insp-row-meta", imp.module));
          btn.addEventListener("click", () => {
            state.selected = { kind: "import", index: idx };
            render();
          });
          el.itemsList.append(btn);
        }
      }
      if (matchedExports.length) {
        el.itemsList.append(elNode("h4", "insp-subhead", `Exports (${matchedExports.length})`));
        for (const { exp, idx } of matchedExports) {
          const isSel = state.selected && state.selected.kind === "export" && state.selected.index === idx;
          const btn = elNode("button", `insp-row-btn${isSel ? " is-selected" : ""}`);
          btn.type = "button";
          const mainLine = elNode("span", "insp-row-name");
          mainLine.append(elNode("code", "", exp.name));
          btn.append(mainLine);
          const metaText = r.mode === "extism" && mod.name === "main"
            ? (exp.callable ? "callable" : "incompatible")
            : `${exp.params}p → ${exp.results}r`;
          btn.append(elNode("span", "insp-row-meta", metaText));
          btn.addEventListener("click", () => {
            state.selected = { kind: "export", index: idx };
            render();
          });
          el.itemsList.append(btn);
        }
      }
    }

    // Back button
    el.backBtn.hidden = !state.history.length;

    // Details pane
    el.detailsBox.innerHTML = "";
    if (!mod || !state.selected) {
      el.detailsBox.append(elNode("p", "insp-quiet", "Select an import or export to inspect its contract and provider."));
    } else if (state.selected.kind === "import") {
      const imp = mod.imports[state.selected.index];
      if (imp) {
        const issues = findingsForImport(r, mod.name, imp.module, imp.name);
        const prov = providerOf(r, imp);

        if (issues.length) {
          for (const f of issues) {
            const box = elNode("div", "insp-detail-issue");
            box.append(elNode("span", "insp-badge insp-badge-issue", f.code));
            box.append(elNode("p", "", f.detail));
            el.detailsBox.append(box);
          }
        } else {
          el.detailsBox.append(elNode(
            "p",
            r.mode === "wasm" ? "insp-quiet" : "insp-ok-text",
            r.mode === "wasm" ? "Inventory item (host unchecked)" : "Import matched"
          ));
        }

        const dl = elNode("dl", "insp-dl");
        const addRow = (k, v, isCode = false) => {
          dl.append(elNode("dt", "", k));
          const dd = elNode("dd", "");
          dd.append(isCode ? elNode("code", "", v) : document.createTextNode(v));
          dl.append(dd);
        };
        addRow("Required by", mod.name, true);
        addRow("Namespace", imp.module, true);
        addRow("Function", imp.name, true);
        addRow("Signature", sigText(imp), true);
        addRow("Provider", prov.label, false);
        el.detailsBox.append(dl);

        if (prov.kind === "module") {
          const followBtn = elNode("button", "insp-action-btn", `Follow provider → ${prov.name}`);
          followBtn.type = "button";
          followBtn.addEventListener("click", () => {
            state.history.push({ moduleIdx: state.moduleIdx, selected: state.selected });
            state.moduleIdx = prov.index;
            const targetMod = r.modules[prov.index];
            const ei = targetMod.exports.findIndex((e) => e.name === imp.name);
            state.selected = ei >= 0 ? { kind: "export", index: ei } : null;
            render();
          });
          el.detailsBox.append(followBtn);
        }

        if (isBlockCandidate(imp)) {
          const note = elNode("div", "insp-note");
          note.append(elNode("strong", "", "Host block guidance"));
          note.append(elNode("p", "", "Declare a block function only if the contract uses Extism memory offsets. A signature alone cannot distinguish an i64 number from an Extism block offset."));
          if (!readonly && state.requestedMode !== "wasm") {
            const declared = state.blocks.includes(imp.name);
            const toggleBtn = elNode("button", "insp-action-btn", declared ? `Remove --block ${imp.name}` : `Declare --block ${imp.name}`);
            toggleBtn.type = "button";
            toggleBtn.addEventListener("click", () => {
              if (declared) state.blocks = state.blocks.filter((b) => b !== imp.name);
              else state.blocks = [...state.blocks, imp.name];
              recheckHostDeclarations();
            });
            note.append(toggleBtn);
          }
          el.detailsBox.append(note);
        }
      }
    } else {
      const exp = mod.exports[state.selected.index];
      if (exp) {
        const dl = elNode("dl", "insp-dl");
        const addRow = (k, v, isCode = false) => {
          dl.append(elNode("dt", "", k));
          const dd = elNode("dd", "");
          dd.append(isCode ? elNode("code", "", v) : document.createTextNode(v));
          dl.append(dd);
        };
        addRow("Export", exp.name, true);
        addRow("Module", mod.name, true);
        addRow("Parameters", String(exp.params), false);
        addRow("Results", String(exp.results), false);
        if (r.mode === "extism" && mod.name === "main") {
          addRow("Extism entry point", exp.callable ? "Callable" : "Incompatible signature", false);
        }
        el.detailsBox.append(dl);

        const users = consumersOf(r, mod.name, exp.name);
        if (users.length) {
          el.detailsBox.append(elNode("h4", "insp-subhead", `Used by (${users.length})`));
          for (const u of users) {
            const btn = elNode("button", "insp-action-btn", `Jump to ${u.moduleName}`);
            btn.type = "button";
            btn.addEventListener("click", () => {
              state.history.push({ moduleIdx: state.moduleIdx, selected: state.selected });
              state.moduleIdx = u.mi;
              state.selected = { kind: "import", index: u.ii };
              render();
            });
            el.detailsBox.append(btn);
          }
        }
      }
    }
  }

  // Wire up events
  for (const btn of el.sampleButtons) {
    btn.addEventListener("click", () => loadSample(btn.dataset.sample));
  }
  el.fileInput.addEventListener("change", (e) => {
    handleFiles(e.target.files);
    el.fileInput.value = "";
  });
  root.addEventListener("dragover", (e) => {
    e.preventDefault();
    root.classList.add("is-dragover");
  });
  root.addEventListener("dragleave", (e) => {
    if (!root.contains(e.relatedTarget)) root.classList.remove("is-dragover");
  });
  root.addEventListener("drop", (e) => {
    e.preventDefault();
    root.classList.remove("is-dragover");
    handleFiles(e.dataTransfer.files);
  });
  el.clearBtn.addEventListener("click", () => {
    resetWorker();
    loadSample("ticket");
  });
  el.searchInput.addEventListener("input", (e) => {
    state.search = e.target.value;
    render();
  });
  el.modeSelect.addEventListener("change", (e) => {
    state.requestedMode = e.target.value;
    recheckHostDeclarations();
  });
  el.wasiToggle.addEventListener("change", (e) => {
    state.wasi = e.target.checked;
    recheckHostDeclarations();
  });
  const addBlockFromInput = () => {
    const name = el.blockInput.value.trim();
    if (!name || state.blocks.includes(name)) return;
    state.blocks = [...state.blocks, name];
    el.blockInput.value = "";
    recheckHostDeclarations();
  };
  el.blockAddBtn.addEventListener("click", addBlockFromInput);
  el.blockInput.addEventListener("keydown", (e) => {
    if (e.key === "Enter") {
      e.preventDefault();
      addBlockFromInput();
    }
  });
  el.backBtn.addEventListener("click", () => {
    if (!state.history.length) return;
    const prev = state.history.pop();
    state.moduleIdx = prev.moduleIdx;
    state.selected = prev.selected;
    render();
  });
  el.dlJsonBtn.addEventListener("click", () => {
    if (!state.report) return;
    downloadFile("inspection-report.json", `${JSON.stringify(state.report, null, 2)}\n`, "application/json; charset=utf-8");
  });
  el.dlHtmlBtn.addEventListener("click", async () => {
    if (!state.report) return;
    try {
      const res = await callWorker("render-html", { report: state.report, origin: state.origin });
      downloadFile("inspection-report.html", res.html, "text/html; charset=utf-8");
    } catch (err) {
      state.error = err.message;
      render();
    }
  });
  el.copyCliBtn.addEventListener("click", async () => {
    if (!navigator.clipboard) return;
    await navigator.clipboard.writeText(el.cliCommand.textContent || "");
    el.copyCliBtn.textContent = "Copied";
    setTimeout(() => (el.copyCliBtn.textContent = "Copy"), 1500);
  });

  // Keyboard shortcut: "/" focuses filter when not typing in an input
  document.addEventListener("keydown", (e) => {
    if (e.key === "/" && !["INPUT", "TEXTAREA", "SELECT"].includes(document.activeElement?.tagName)) {
      e.preventDefault();
      el.searchInput.focus();
    }
  });

  // Load initial ticket example immediately
  loadSample("ticket");
}
