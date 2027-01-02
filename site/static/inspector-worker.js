// Web Worker for local core Wasm metadata scanning, Extism checks and offline HTML export.
// Guest bytes stay in memory only. No guest code is compiled or instantiated.

const MAX_TOTAL_BYTES = 52_428_800; // 50 MiB
const MAX_REPORT_BYTES = 8_388_608; // 8 MiB
const MAX_MODULES = 128;
const MAX_ITEMS = 65_536;
const MAX_NAME_BYTES = 4_096;

const KNOWN_TYPES = new Set(["i32", "i64", "f32", "f64", "v128", "funcref", "externref", "ref"]);

const ENV_SIGNATURES = new Map([
  ["alloc", [["i64"], ["i64"]]],
  ["free", [["i64"], []]],
  ["length", [["i64"], ["i64"]]],
  ["length_unsafe", [["i64"], ["i64"]]],
  ["input_offset", [[], ["i64"]]],
  ["input_length", [[], ["i64"]]],
  ["input_load_u8", [["i64"], ["i32"]]],
  ["input_load_u64", [["i64"], ["i64"]]],
  ["output_set", [["i64", "i64"], []]],
  ["error_set", [["i64"], []]],
  ["store_u8", [["i64", "i32"], []]],
  ["store_u64", [["i64", "i64"], []]],
  ["load_u8", [["i64"], ["i32"]]],
  ["load_u64", [["i64"], ["i64"]]],
  ["config_get", [["i64"], ["i64"]]],
  ["var_get", [["i64"], ["i64"]]],
  ["var_set", [["i64", "i64"], []]],
  ["log_trace", [["i64"], []]],
  ["log_debug", [["i64"], []]],
  ["log_info", [["i64"], []]],
  ["log_warn", [["i64"], []]],
  ["log_error", [["i64"], []]],
  ["get_log_level", [[], ["i32"]]],
  ["http_request", [["i64", "i64"], ["i64"]]],
  ["http_status_code", [[], ["i32"]]],
  ["http_headers", [[], ["i64"]]],
]);

const textDecoder = new TextDecoder("utf-8", { fatal: true });

class ScanError extends Error {
  constructor(moduleName, offset, message) {
    super(`${moduleName} (byte ${offset}): ${message}`);
    this.module = moduleName;
    this.offset = offset;
    this.detail = message;
  }
}

class Cursor {
  constructor(bytes, moduleName) {
    this.bytes = bytes;
    this.pos = 0;
    this.module = moduleName;
  }
  err(msg) {
    return new ScanError(this.module, this.pos, msg);
  }
  readU8() {
    if (this.pos >= this.bytes.length) throw this.err("Unexpected end of module.");
    return this.bytes[this.pos++];
  }
  readU32() {
    let result = 0;
    let shift = 0;
    for (let i = 0; i < 5; i++) {
      const b = this.readU8();
      if (i === 4 && (b & 0xf0) !== 0) throw this.err("Invalid u32 LEB128 encoding.");
      result |= (b & 0x7f) << shift;
      if ((b & 0x80) === 0) return result >>> 0;
      shift += 7;
    }
    throw this.err("Invalid u32 LEB128 encoding.");
  }
  skipSleb(maxBytes) {
    for (let i = 0; i < maxBytes; i++) {
      const b = this.readU8();
      if ((b & 0x80) === 0) return;
    }
    throw this.err("Invalid signed LEB128 encoding.");
  }
  readName() {
    const len = this.readU32();
    if (len > MAX_NAME_BYTES) throw this.err("Name exceeds maximum length.");
    if (len > this.bytes.length - this.pos) throw this.err("Name extends past end of module.");
    const slice = this.bytes.subarray(this.pos, this.pos + len);
    this.pos += len;
    try {
      return textDecoder.decode(slice);
    } catch {
      throw this.err("Invalid UTF-8 in name.");
    }
  }
  readValtype() {
    const b = this.readU8();
    switch (b) {
      case 0x7f: return "i32";
      case 0x7e: return "i64";
      case 0x7d: return "f32";
      case 0x7c: return "f64";
      case 0x7b: return "v128";
      case 0x70: return "funcref";
      case 0x6f: return "externref";
      case 0x63:
      case 0x64:
        this.skipSleb(5);
        return "ref";
      case 0x6d: case 0x6e: case 0x71: case 0x72: case 0x73:
      case 0x6a: case 0x6b: case 0x6c: case 0x69: case 0x68:
        return "ref";
      default:
        throw this.err("Unknown WebAssembly value type.");
    }
  }
  readValtypes() {
    const n = this.readU32();
    if (n > MAX_ITEMS) throw this.err("Too many value types in signature.");
    const out = [];
    for (let i = 0; i < n; i++) out.push(this.readValtype());
    return out;
  }
  skipLimits() {
    const flags = this.readU8();
    const isMem64 = (flags & 0x04) !== 0;
    const hasMax = (flags & 0x01) !== 0;
    if (isMem64) {
      this.skipSleb(10);
      if (hasMax) this.skipSleb(10);
    } else {
      this.readU32();
      if (hasMax) this.readU32();
    }
  }
}

function scanWasm(name, bytes) {
  if (bytes.length > MAX_TOTAL_BYTES) {
    throw new ScanError(name, 0, "Module exceeds 50 MiB limit.");
  }
  if (bytes.length < 8) {
    throw new ScanError(name, 0, "Module is shorter than the 8-byte WebAssembly header.");
  }
  if (bytes[0] !== 0x00 || bytes[1] !== 0x61 || bytes[2] !== 0x73 || bytes[3] !== 0x6d) {
    throw new ScanError(name, 0, "Input is not a binary WebAssembly module. For .wat text files, run extism-blood inspect locally.");
  }
  if (bytes[4] === 0x0d && bytes[5] === 0x00 && bytes[6] === 0x01 && bytes[7] === 0x00) {
    throw new ScanError(name, 4, "WebAssembly components are not supported yet. Inspect a core Wasm module instead.");
  }
  if (bytes[4] !== 0x01 || bytes[5] !== 0x00 || bytes[6] !== 0x00 || bytes[7] !== 0x00) {
    throw new ScanError(name, 4, "Unsupported WebAssembly binary version.");
  }

  const c = new Cursor(bytes, name);
  c.pos = 8;
  const types = [];
  const imports = [];
  const nonFuncImports = [];
  const funcTypeIndices = [];
  const exports = [];
  const exportSigs = new Map();

  while (c.pos < bytes.length) {
    const sectionId = c.readU8();
    const sectionLen = c.readU32();
    if (sectionLen > bytes.length - c.pos) {
      throw c.err("Section length extends past end of module.");
    }
    const sectionEnd = c.pos + sectionLen;

    if (sectionId === 1) {
      const count = c.readU32();
      if (count > MAX_ITEMS) throw c.err("Type section exceeds item limit.");
      for (let i = 0; i < count; i++) {
        const form = c.readU8();
        if (form !== 0x60) throw c.err("Unsupported type definition (only core function types are supported).");
        types.push({ params: c.readValtypes(), results: c.readValtypes() });
      }
      if (c.pos !== sectionEnd) throw c.err("Type section length mismatch.");
    } else if (sectionId === 2) {
      const count = c.readU32();
      if (count > MAX_ITEMS) throw c.err("Import section exceeds item limit.");
      for (let i = 0; i < count; i++) {
        const modName = c.readName();
        const itemName = c.readName();
        const kind = c.readU8();
        if (kind === 0x00) {
          const typeIdx = c.readU32();
          if (typeIdx >= types.length) throw c.err("Import references unknown type index.");
          const ft = types[typeIdx];
          imports.push({ module: modName, name: itemName, params: [...ft.params], results: [...ft.results] });
          funcTypeIndices.push(typeIdx);
        } else if (kind === 0x01) {
          c.readValtype();
          c.skipLimits();
          nonFuncImports.push([modName, itemName]);
        } else if (kind === 0x02) {
          c.skipLimits();
          nonFuncImports.push([modName, itemName]);
        } else if (kind === 0x03) {
          c.readValtype();
          c.readU8();
          nonFuncImports.push([modName, itemName]);
        } else if (kind === 0x04) {
          c.readU8();
          c.readU32();
          nonFuncImports.push([modName, itemName]);
        } else {
          throw c.err("Unknown import descriptor kind.");
        }
      }
      if (c.pos !== sectionEnd) throw c.err("Import section length mismatch.");
    } else if (sectionId === 3) {
      const count = c.readU32();
      if (count > MAX_ITEMS) throw c.err("Function section exceeds item limit.");
      for (let i = 0; i < count; i++) {
        const typeIdx = c.readU32();
        if (typeIdx >= types.length) throw c.err("Function references unknown type index.");
        funcTypeIndices.push(typeIdx);
      }
      if (c.pos !== sectionEnd) throw c.err("Function section length mismatch.");
    } else if (sectionId === 7) {
      const count = c.readU32();
      if (count > MAX_ITEMS) throw c.err("Export section exceeds item limit.");
      for (let i = 0; i < count; i++) {
        const expName = c.readName();
        const kind = c.readU8();
        const index = c.readU32();
        if (kind === 0x00) {
          if (index >= funcTypeIndices.length) throw c.err("Export references unknown function index.");
          const ft = types[funcTypeIndices[index]];
          const hasNul = expName.includes("\0");
          const callable = !hasNul && ft.params.length === 0
            && (ft.results.length === 0 || (ft.results.length === 1 && ft.results[0] === "i32"));
          exports.push({ name: expName, params: ft.params.length, results: ft.results.length, callable });
          exportSigs.set(expName, [ft.params, ft.results]);
        }
      }
      if (c.pos !== sectionEnd) throw c.err("Export section length mismatch.");
    } else {
      c.pos = sectionEnd;
    }
  }

  return {
    info: { name, bytes: bytes.length, imports, exports },
    exportSigs,
    nonFuncImports,
  };
}

function sigText(params, results) {
  return `(${params.join(", ")}) -> (${results.join(", ")})`;
}

function sameList(a, b) {
  return a.length === b.length && a.every((v, i) => v === b[i]);
}

function inspectModules(entries, requestedMode, wasi, blocks) {
  if (!entries.length || entries.length > MAX_MODULES) {
    throw new Error("Provide between 1 and 128 WebAssembly modules.");
  }
  let total = 0;
  const seen = new Set();
  const scanned = [];
  for (const entry of entries) {
    if (!entry.name || seen.has(entry.name)) {
      throw new Error(`Duplicate or empty module name: ${entry.name || "(empty)"}`);
    }
    seen.add(entry.name);
    if (entry.bytes.length > MAX_TOTAL_BYTES - total) {
      throw new Error("Combined module size exceeds 50 MiB.");
    }
    total += entry.bytes.length;
    scanned.push(scanWasm(entry.name, entry.bytes));
  }
  if (scanned[scanned.length - 1].info.name !== "main") {
    throw new Error('The final module must be named "main".');
  }

  let isPlugin = wasi || blocks.length > 0 || scanned.length > 1;
  for (const s of scanned) {
    for (const imp of s.info.imports) {
      if (imp.module.startsWith("extism:host/")) isPlugin = true;
    }
  }
  const mode = requestedMode === "auto" ? (isPlugin ? "extism" : "wasm") : requestedMode;

  const findings = [];
  if (mode === "extism") {
    const blockSet = new Set(blocks);
    const provided = new Map();
    for (const s of scanned) {
      const source = s.info.name;
      for (const imp of s.info.imports) {
        if (imp.module === "extism:host/env") {
          const expected = ENV_SIGNATURES.get(imp.name);
          if (!expected) {
            findings.push({
              source, module: imp.module, name: imp.name,
              code: "Missing", detail: "Supply this import in the host or a linked module.",
            });
          } else if (!sameList(imp.params, expected[0]) || !sameList(imp.results, expected[1])) {
            findings.push({
              source, module: imp.module, name: imp.name,
              code: "WrongSignature",
              detail: `Expected ${sigText(imp.params, imp.results)}, found ${sigText(expected[0], expected[1])}.`,
            });
          }
        } else if (imp.module === "extism:host/user") {
          if (blockSet.has(imp.name)) {
            if (!sameList(imp.params, ["i64"]) || !sameList(imp.results, ["i64"])) {
              findings.push({
                source, module: imp.module, name: imp.name,
                code: "WrongSignature",
                detail: `Expected ${sigText(imp.params, imp.results)}, found (i64) -> (i64).`,
              });
            }
          } else {
            findings.push({
              source, module: imp.module, name: imp.name,
              code: "Missing", detail: "Supply this import in the host or a linked module.",
            });
          }
        } else if (imp.module === "wasi_snapshot_preview1") {
          if (!wasi) {
            findings.push({
              source, module: imp.module, name: imp.name,
              code: "WasiDisabled", detail: "Check whether your host should enable WASI Preview 1.",
            });
          }
        } else {
          const exportsMap = provided.get(imp.module);
          const sig = exportsMap ? exportsMap.get(imp.name) : undefined;
          if (!sig) {
            findings.push({
              source, module: imp.module, name: imp.name,
              code: "Missing", detail: "Supply this import in the host or a linked module.",
            });
          } else if (!sameList(imp.params, sig[0]) || !sameList(imp.results, sig[1])) {
            findings.push({
              source, module: imp.module, name: imp.name,
              code: "WrongSignature",
              detail: `Expected ${sigText(imp.params, imp.results)}, found ${sigText(sig[0], sig[1])}.`,
            });
          }
        }
      }
      for (const [modName, itemName] of s.nonFuncImports) {
        if (modName === "wasi_snapshot_preview1" && !wasi) {
          findings.push({
            source, module: modName, name: itemName,
            code: "WasiDisabled", detail: "Check whether your host should enable WASI Preview 1.",
          });
        } else if (provided.has(modName)) {
          findings.push({
            source, module: modName, name: itemName,
            code: "Deferred", detail: "Wasmtime needs to check this import at run time.",
          });
        } else if (modName !== "extism:host/env") {
          findings.push({
            source, module: modName, name: itemName,
            code: "Missing", detail: "Supply this import in the host or a linked module.",
          });
        }
      }
      if (source !== "main") provided.set(source, s.exportSigs);
    }
  }

  return {
    schemaVersion: 1,
    mode,
    wasi: mode === "wasm" ? false : Boolean(wasi),
    blocks: mode === "wasm" ? [] : [...blocks],
    modules: scanned.map((s) => s.info),
    findings,
  };
}

function validateReport(r) {
  if (!r || typeof r !== "object" || r.schemaVersion !== 1) return false;
  if (r.mode !== "extism" && r.mode !== "wasm") return false;
  if (typeof r.wasi !== "boolean" || !Array.isArray(r.blocks)) return false;
  if (!Array.isArray(r.modules) || !r.modules.length || r.modules.length > MAX_MODULES) return false;
  if (!Array.isArray(r.findings)) return false;
  if (r.mode === "wasm" && (r.wasi || r.blocks.length || r.findings.length)) return false;
  const seen = new Set();
  for (const m of r.modules) {
    if (!m || typeof m.name !== "string" || !m.name || seen.has(m.name)) return false;
    if (typeof m.bytes !== "number" || m.bytes < 0) return false;
    if (!Array.isArray(m.imports) || !Array.isArray(m.exports)) return false;
    seen.add(m.name);
    for (const imp of m.imports) {
      if (!imp || typeof imp.module !== "string" || typeof imp.name !== "string") return false;
      if (!Array.isArray(imp.params) || !Array.isArray(imp.results)) return false;
      if (!imp.params.every((t) => KNOWN_TYPES.has(t)) || !imp.results.every((t) => KNOWN_TYPES.has(t))) return false;
    }
    for (const exp of m.exports) {
      if (!exp || typeof exp.name !== "string" || typeof exp.params !== "number" || typeof exp.results !== "number" || typeof exp.callable !== "boolean") return false;
    }
  }
  if (r.modules[r.modules.length - 1].name !== "main") return false;
  return r.findings.every(
    (f) => f && typeof f.source === "string" && seen.has(f.source)
      && typeof f.module === "string" && typeof f.name === "string"
      && typeof f.code === "string" && typeof f.detail === "string"
  );
}

function escapeHtml(value) {
  return String(value)
    .replaceAll("&", "&amp;")
    .replaceAll("<", "&lt;")
    .replaceAll(">", "&gt;")
    .replaceAll('"', "&quot;")
    .replaceAll("'", "&#39;");
}

function renderHtmlReport(report, origin) {
  const scopeText = report.mode === "wasm"
    ? "Function inventory only. Host declarations were not checked."
    : report.findings.length
      ? "Unresolved imports"
      : "All imports matched.";
  const sourceText = origin === "imported"
    ? "Imported JSON. Checks were not repeated."
    : origin === "browser"
      ? "Browser metadata scan. The guest did not run. Run extism-blood inspect for Wasmtime runtime checks."
      : "Built-in sample report. The guest did not run.";

  const totalImports = report.modules.reduce((acc, m) => acc + m.imports.length, 0);
  const totalExports = report.modules.reduce((acc, m) => acc + m.exports.length, 0);

  const findImportAnchor = (src, mod, name) => {
    const mi = report.modules.findIndex((m) => m.name === src);
    if (mi < 0) return null;
    const ii = report.modules[mi].imports.findIndex((imp) => imp.module === mod && imp.name === name);
    return ii >= 0 ? `#m${mi}-i${ii}` : null;
  };

  const hasFinding = (src, mod, name) =>
    report.findings.some((f) => f.source === src && f.module === mod && f.name === name);

  const providerCell = (imp) => {
    if (imp.module === "extism:host/env") return "Extism kernel";
    if (imp.module === "extism:host/user") return "Host function";
    if (imp.module === "wasi_snapshot_preview1") return "WASI Preview 1";
    const pi = report.modules.findIndex((m) => m.name === imp.module && m.name !== "main");
    if (pi >= 0) return `<a href="#m${pi}">Module <code>${escapeHtml(report.modules[pi].name)}</code></a>`;
    return "External";
  };

  const consumersOf = (modName, expName) => {
    const out = [];
    report.modules.forEach((m, mi) => {
      m.imports.forEach((imp, ii) => {
        if (imp.module === modName && imp.name === expName) out.push([mi, ii]);
      });
    });
    return out;
  };

  const out = [];
  out.push(`<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; style-src 'unsafe-inline'; base-uri 'none'; form-action 'none'">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Extism | Inspection report</title>
<style>
:root{color-scheme:light dark;--bg:#f6f7fb;--ink:#1b1c36;--quiet:#585b78;--card:#fff;--line:#d3d7e6;--link:#2747b5;--ok:#1c6b43;--issue:#b80f2c;--issue-bg:#fbe8ec}
@media screen and (prefers-color-scheme:dark){:root{--bg:#151630;--ink:#e9eaf6;--quiet:#a5a8c6;--card:#1e2042;--line:#454974;--link:#aec2ff;--ok:#6be0a3;--issue:#ff9faf;--issue-bg:#3a1a33}}
body{background:var(--bg);color:var(--ink);font:1rem/1.55 system-ui,sans-serif;max-width:58rem;margin:auto;padding:clamp(1rem,4vw,3rem);overflow-wrap:anywhere}
h1,h2,h3{line-height:1.25}h1{margin:0 0 .5rem}h2{margin-top:1.6rem}
header,footer{font-size:.9rem;color:var(--quiet);border-bottom:1px solid var(--line);padding:.75rem 0;margin-bottom:1.4rem}
footer{border-bottom:0;border-top:1px solid var(--line);margin-top:2rem;margin-bottom:0}
section,article,nav{padding:1rem 1.25rem;border:1px solid var(--line);background:var(--card);border-radius:.75rem;margin:1rem 0}
article{border-left:5px solid var(--issue)}article p{margin:.25rem 0}nav a{display:inline-block;margin-right:1rem}
.meta{color:var(--quiet);font-size:.95rem}.badge{display:inline-block;padding:.15rem .55rem;border-radius:.4rem;font-size:.82rem;font-weight:700}
.badge-issue{background:var(--issue-bg);color:var(--issue)}.badge-ok{border:1px solid var(--ok);color:var(--ok)}
a{color:var(--link)}code{font:.95em/1.5 ui-monospace,monospace;white-space:pre-wrap}
table{width:100%;table-layout:fixed;border-collapse:collapse;text-align:left}
th,td{padding:.5rem .35rem;border-bottom:1px solid var(--line);vertical-align:top}
th{font-size:.85rem;color:var(--quiet)}tr:target{outline:2px solid var(--link);outline-offset:2px}
@media(max-width:34rem){section,article,nav{padding:.7rem}td,th{font-size:.8rem}}
@media print{:root{color-scheme:light}body{background:white;padding:0;font-size:10pt}tr,article{break-inside:avoid}h2,h3{break-after:avoid}}
</style></head><body><header id="top">extism-blood-sdk &nbsp; / &nbsp; Inspection report</header><main>`);

  out.push(`<h1>${escapeHtml(scopeText)}</h1><p class="meta">${escapeHtml(sourceText)}</p>`);
  out.push(`<p>Modules ${report.modules.length} · Imports ${totalImports} · Exports ${totalExports} · Findings ${report.findings.length}</p><nav aria-label="Modules">`);
  report.modules.forEach((m, i) => out.push(`<a href="#m${i}">${escapeHtml(m.name)}</a>`));
  out.push("</nav>");

  if (report.findings.length) {
    out.push("<h2>What needs attention</h2>");
    for (const f of report.findings) {
      const anchor = findImportAnchor(f.source, f.module, f.name);
      const jump = anchor ? ` · <a href="${anchor}">Inspect import</a>` : "";
      out.push(`<article><span class="badge badge-issue">${escapeHtml(f.code)}</span>${jump}<p><code>${escapeHtml(f.source)}</code> needs <code>${escapeHtml(f.module)} → ${escapeHtml(f.name)}</code></p><p>${escapeHtml(f.detail)}</p></article>`);
    }
  }

  report.modules.forEach((m, index) => {
    const role = m.name === "main" ? "main module" : "linked module";
    out.push(`<section id="m${index}"><h2>Module <code>${escapeHtml(m.name)}</code></h2><p class="meta">${role} · ${m.bytes} input bytes</p>`);
    out.push(`<h3>Function imports (${m.imports.length})</h3>`);
    if (m.imports.length) {
      out.push("<table><thead><tr><th>Namespace</th><th>Function</th><th>Signature</th><th>Provider</th></tr></thead><tbody>");
      m.imports.forEach((imp, j) => {
        const flag = hasFinding(m.name, imp.module, imp.name) ? ' <span class="badge badge-issue">Issue</span>' : "";
        out.push(`<tr id="m${index}-i${j}"><td><code>${escapeHtml(imp.module)}</code></td><td><code>${escapeHtml(imp.name)}</code>${flag}</td><td><code>${escapeHtml(sigText(imp.params, imp.results))}</code></td><td>${providerCell(imp)}</td></tr>`);
      });
      out.push("</tbody></table>");
    }
    if (m.name === "main" || m.exports.length) {
      out.push(`<h3>Function exports (${m.exports.length})</h3>`);
      if (m.exports.length) {
        out.push("<table><thead><tr><th>Function</th><th>Parameters</th><th>Results</th>");
        if (report.mode === "extism" && m.name === "main") out.push("<th>Entry point</th>");
        if (m.name !== "main") out.push("<th>Used by</th>");
        out.push("</tr></thead><tbody>");
        m.exports.forEach((exp, k) => {
          out.push(`<tr id="m${index}-e${k}"><td><code>${escapeHtml(exp.name)}</code></td><td>${exp.params}</td><td>${exp.results}</td>`);
          if (report.mode === "extism" && m.name === "main") {
            out.push(exp.callable ? "<td>Callable</td>" : "<td>Incompatible</td>");
          }
          if (m.name !== "main") {
            const users = consumersOf(m.name, exp.name);
            if (!users.length) {
              out.push('<td class="meta">None</td>');
            } else {
              const links = users.map(([ci, cj]) => `<a href="#m${ci}-i${cj}"><code>${escapeHtml(report.modules[ci].name)}</code></a>`).join(", ");
              out.push(`<td>${links}</td>`);
            }
          }
          out.push("</tr>");
        });
        out.push("</tbody></table>");
      }
    }
    out.push("</section>");
  });

  out.push("<h2>Inspection scope</h2><p>Function imports and exports. The export table gives parameter and result counts only.</p>");
  if (report.mode === "extism") {
    out.push(`<p>WASI Preview 1 ${report.wasi ? "on" : "off"} · Block declarations ${report.blocks.length}</p>`);
    for (const block of report.blocks) out.push(`<p><code>${escapeHtml(block)}</code></p>`);
  }
  out.push(`</main><footer>Report version ${report.schemaVersion} · <a href="#top">Back to top</a></footer></body></html>\n`);
  return out.join("");
}

function decodeBase64(b64) {
  const clean = b64.replace(/\s+/g, "");
  const bin = atob(clean);
  const out = new Uint8Array(bin.length);
  for (let i = 0; i < bin.length; i++) out[i] = bin.charCodeAt(i);
  return out;
}

function basename(path) {
  return String(path).split(/[\\/]/).pop() || String(path);
}

function parseManifest(manifestText, fileMap, requestedMode, wasiOverride, blocksOverride) {
  if (manifestText.length > MAX_REPORT_BYTES) {
    throw new Error("JSON file exceeds 8 MiB limit.");
  }
  const data = JSON.parse(manifestText);
  // Check if this JSON is a saved inspection report first
  if (data && typeof data === "object" && "schemaVersion" in data) {
    if (!validateReport(data)) {
      throw new Error("Unsupported or invalid inspection report (only schema version 1 is supported).");
    }
    return { report: data, origin: "imported", warnings: [], resolvedModules: null };
  }
  // Otherwise treat as an Extism manifest ({ wasm: [...] })
  if (!data || typeof data !== "object" || !Array.isArray(data.wasm) || !data.wasm.length) {
    throw new Error("Unrecognized JSON file. Select a saved inspection report or an Extism manifest with a wasm array.");
  }
  const warnings = [];
  const entries = [];
  const rawList = data.wasm;
  let mainIndex = -1;
  for (let i = 0; i < rawList.length; i++) {
    if (rawList[i] && rawList[i].name === "main") mainIndex = i;
  }
  if (mainIndex < 0) mainIndex = rawList.length - 1;

  for (let i = 0; i < rawList.length; i++) {
    const item = rawList[i];
    if (!item || typeof item !== "object") continue;
    const isMain = i === mainIndex;
    const modName = isMain ? "main" : (typeof item.name === "string" && item.name ? item.name : `module_${i}`);
    if (typeof item.url === "string") {
      warnings.push(`Blocked remote URL for module "${modName}". The browser inspector never downloads manifest URLs.`);
      continue;
    }
    let bytes = null;
    if (typeof item.data === "string") {
      bytes = decodeBase64(item.data);
    } else if (typeof item.path === "string") {
      const base = basename(item.path);
      const matches = fileMap.get(base) || [];
      if (matches.length === 0) {
        warnings.push(`Missing local file "${base}" for module "${modName}". Select it together with the manifest.`);
        continue;
      }
      if (matches.length > 1) {
        warnings.push(`Ambiguous file name "${base}" for module "${modName}". Select only one file with this name.`);
        continue;
      }
      bytes = matches[0];
    } else {
      warnings.push(`Module "${modName}" has no local path or base64 data.`);
      continue;
    }
    entries.push({ name: modName, bytes });
  }
  if (!entries.length) {
    throw new Error(warnings.join(" ") || "No inspectable modules found in manifest.");
  }
  // Ensure main is last to match SDK link order
  const ordered = [
    ...entries.filter((e) => e.name !== "main"),
    ...entries.filter((e) => e.name === "main"),
  ];
  if (ordered[ordered.length - 1].name !== "main") {
    ordered[ordered.length - 1].name = "main";
  }
  const report = inspectModules(ordered, requestedMode, wasiOverride, blocksOverride);
  return { report, origin: "browser", warnings, resolvedModules: ordered };
}

self.addEventListener("message", (event) => {
  const { id, type, payload } = event.data || {};
  try {
    if (type === "scan-wasm") {
      const report = inspectModules(payload.entries, payload.mode, payload.wasi, payload.blocks);
      self.postMessage({ id, ok: true, report, origin: "browser", warnings: [] });
    } else if (type === "parse-json") {
      const fileMap = new Map();
      for (const f of payload.auxFiles || []) {
        const key = basename(f.name);
        if (!fileMap.has(key)) fileMap.set(key, []);
        fileMap.get(key).push(f.bytes);
      }
      const res = parseManifest(payload.text, fileMap, payload.mode, payload.wasi, payload.blocks);
      self.postMessage({ id, ok: true, ...res });
    } else if (type === "render-html") {
      const html = renderHtmlReport(payload.report, payload.origin);
      self.postMessage({ id, ok: true, html });
    } else {
      throw new Error(`Unknown worker action: ${type}`);
    }
  } catch (err) {
    self.postMessage({ id, ok: false, error: err instanceof Error ? err.message : String(err) });
  }
});
